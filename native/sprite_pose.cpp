#include "sprite_pose.hpp"
#include <godot_cpp/classes/rendering_server.hpp>

void FastKitCanvas::_bind_methods() {
    ClassDB::bind_method(D_METHOD("describe","frame","next"), &FastKitCanvas::describe);
    ClassDB::bind_method(D_METHOD("prepare", "frame", "next", "parts", "pairs"), &FastKitCanvas::prepare);
    ClassDB::bind_method(D_METHOD("display", "bank", "parent", "frame", "next", "weight", "alpha_weight"), &FastKitCanvas::display, DEFVAL(0.0));
    ClassDB::bind_method(D_METHOD("rendered_parts"), &FastKitCanvas::rendered_parts);
    ClassDB::bind_method(D_METHOD("slot_count"), &FastKitCanvas::slot_count);
    ClassDB::bind_method(D_METHOD("order","root","actors"), &FastKitCanvas::order);
    ClassDB::bind_method(D_METHOD("enable_gpu","shader"), &FastKitCanvas::enable_gpu);
    ClassDB::bind_method(D_METHOD("on_gpu"), &FastKitCanvas::on_gpu);
    ClassDB::bind_method(D_METHOD("cpu_feedback","active"), &FastKitCanvas::cpu_feedback);
    ClassDB::bind_method(D_METHOD("clear"), &FastKitCanvas::clear);
}

FastKitCanvas::FastKitCanvas() : interpolate(internal::get_builtin_method(
        GDEXTENSION_VARIANT_TYPE_TRANSFORM2D, "interpolate_with", 359399686)) {}

FastKitCanvas::~FastKitCanvas() { clear(); }

void FastKitCanvas::clear() {
    restore();
    batches.clear();
    release_gpu();
    blocked = false;
    auto *rs = RenderingServer::get_singleton();
    if (rs) for (const auto &s : slots) rs->free_rid(s.item);
    bound_bank = bound_revision = 0;
    slots.clear();
    frames.clear();
    pages.clear();
}

bool FastKitCanvas::prepare(int frame, int next, const Array &parts, const Array &pairs) {
    if (frames.count(key(frame,next)) || frames.size()>=128) return false;
    if (frame < 0 || next < 0 || frame >= 65536 || next >= 65536 || parts.size() > 256) return false;
    Frame prepared;
    for (int i = 0; i < parts.size(); ++i) {
        if (parts[i].get_type() != Variant::ARRAY) return false;
        const Array row = parts[i];
        if (row.size() < 3 || row.size() > 5 || row[1].get_type() != Variant::RECT2 || row[2].get_type() != Variant::TRANSFORM2D) return false;
        Ref<Texture2D> image = row[0];
        const String blend = row.size() > 3 ? String(row[3]) : String();
        if (image.is_null() || (!blend.is_empty() && blend != "normal")) return false;
        Part p;
        p.texture = image;
        if (row.size() == 5) {
            p.clip = true;
            p.alpha_from = p.alpha_to = double(row[4]);
        }
        p.region = Rect2(row[1]);
        p.from = Transform2D(row[2]);
        prepared.parts.push_back(p);
    }
    for (int i = 0; i < pairs.size(); ++i) {
        if (pairs[i].get_type() != Variant::ARRAY) return false;
        const Array pair = pairs[i];
        if ((pair.size() != 3 && pair.size() != 5) || pair[1].get_type() != Variant::TRANSFORM2D || pair[2].get_type() != Variant::TRANSFORM2D) return false;
        const int k = int(pair[0]);
        if (k < 0 || k >= int(prepared.parts.size())) return false;
        auto &p = prepared.parts[k];
        if (p.from != Transform2D(pair[1])) return false;
        Transform2D to = pair[2];
        if (to != p.from) p.tween.emplace(k,p.from,to);
        else p.tween.reset();
        if (pair.size() == 5) {
            if (!p.clip || p.alpha_from != double(pair[3])) return false;
            p.alpha_to = double(pair[4]);
        }
    }
    prepared.revision = ++revision;
    for (size_t i = 0; i < prepared.parts.size(); ++i) {
        Part &p = prepared.parts[i];
        if (p.tween && p.tween->prepared && !p.tween->constant_basis) {
            for (int j : prepared.dynamic) {
                const auto &other = prepared.parts[j];
                if (other.tween && p.tween->same_basis(*other.tween)) {
                    p.axes_from = j;
                    break;
                }
            }
        }
        if (p.tween || p.alpha_from != p.alpha_to) prepared.dynamic.push_back(int(i));
    }
    frames[key(frame, next)] = std::move(prepared);
    return true;
}

// Geometry uses the fractional visual clock. Live alpha uses the host's
// original, separately sampled 60 Hz opacity clock, including on 120 Hz.
bool FastKitCanvas::display(const Ref<FastKitCanvas> &bank, RID parent, int frame, int next, double weight, double alpha_weight) {
    if (bank.is_null() || bank.ptr()==this || !(weight>=0 && weight<=1) || !interpolate || !parent.is_valid() || frame < 0 || next < 0 || frame >= 65536 || next >= 65536) return false;
    auto found = bank->frames.find(key(frame, next));
    if (found == bank->frames.end()) return false;
    auto &source = found->second;
    auto *rs = RenderingServer::get_singleton();
    if (!rs) return false;
    if (bank->shader.is_valid() && !source.checked_gpu && !blocked) {
        source.checked_gpu=true;
        bank->build_geometry(source);
    }
    if (source.geometry && !blocked && bank.ptr()!=this) {
        auto &geometry = *source.geometry;
        if (!on_gpu()) {
            for (const auto &slot : slots) rs->free_rid(slot.item);
            slots.clear();
            bound_bank = bound_revision = 0;
            gpu_parent = parent;
            gpu_item = rs->canvas_item_create();
            rs->canvas_item_set_parent(gpu_item,parent);
        }
        if (bound_bank!=bank->get_instance_id() || bound_revision!=source.revision) {
            rs->canvas_item_set_custom_rect(gpu_item,true,geometry.bounds);
            rs->canvas_item_set_material(gpu_item,geometry.page->material);
            bool changed=textures.size()!=source.parts.size();
            for (size_t i=0;!changed && i<textures.size();++i)
                changed=textures[i]!=source.parts[i].texture->get_rid();
            if (changed) {
                rs->canvas_item_clear(gpu_item);
                textures.resize(source.parts.size());
                for (size_t i=0;i<textures.size();++i) {
                    textures[i]=source.parts[i].texture->get_rid();
                    rs->canvas_item_add_texture_rect(gpu_item,Rect2(float(i*2),0,1,1),textures[i]);
                }
            }
            active_bank = bank;
            bound_bank = bank->get_instance_id();
            bound_revision = source.revision;
            current = frame;
            following = next;
        }
        displayed_weight = weight;
        displayed_alpha = alpha_weight;
        static const StringName clock("pose_clock");
        rs->canvas_item_set_instance_shader_parameter(gpu_item,clock,Vector3(weight,alpha_weight,geometry.layer));
        return true;
    }
    if (on_gpu()) release_gpu();
    // Per-actor cursor stays valid when another actor samples the shared frame.
    const bool bound = bound_bank == bank->get_instance_id() && bound_revision == source.revision;
    if (bound && displayed_weight == weight && displayed_alpha == alpha_weight) return true;
    displayed_weight = weight;
    displayed_alpha = alpha_weight;
    // Multiple actors can interleave different sub-frame times. Look up the
    // geometry only. Each actor still supplies its own quantized alpha clock.
    auto *snapshot = &source.samples[source.last];
    if (snapshot->weight != weight || snapshot->poses.empty()) {
        unsigned k = 1;
        for (; k < source.samples.size(); ++k) {
            auto &candidate = source.samples[(source.last + k) % source.samples.size()];
            if (!candidate.poses.empty() && candidate.weight == weight) {
                snapshot = &candidate;
                break;
            }
        }
        if (k == source.samples.size()) {
            source.last = (source.last + 1) % source.samples.size();
            snapshot = &source.samples[source.last];
            auto &out = snapshot->poses;
            if (out.empty()) {
                out.reserve(source.parts.size());
                for (const auto &part : source.parts) out.push_back(part.from);
            }
            for (int i : source.dynamic) {
                auto &p = source.parts[i];
                if (weight <= 0.0 || !p.tween) {
                    out[i] = p.from;
                } else if (p.tween->prepared) {
                    out[i] = p.axes_from < 0 ? p.tween->at(real_t(weight)) :
                        p.tween->with_basis(out[p.axes_from],real_t(weight));
                } else {
                    const void *args[2] = {&p.tween->to, &weight};
                    interpolate(&p.from, args, &out[i], 2);
                }
            }
            snapshot->weight = weight;
        }
    }
    const auto &poses = snapshot->poses;
    // Within the same authored frame only animated channels can change.
    // On rebind always compare every slot, including hidden trailing pieces.
    if (bound) {
        for (int i : source.dynamic) {
            auto &slot = slots[i];
            const auto &part = source.parts[i];
            if (slot.pose != poses[i]) {
                rs->canvas_item_set_transform(slot.item, poses[i]);
                slot.pose = poses[i];
            }
            const double opacity = part.alpha_from + (part.alpha_to - part.alpha_from) * alpha_weight;
            if (slot.opacity != opacity) {
                rs->canvas_item_set_self_modulate(slot.item, Color(1,1,1,opacity));
                slot.opacity = opacity;
            }
        }
        return true;
    }
    bound_bank = bank->get_instance_id();
    bound_revision = source.revision;
    while (slots.size() < source.parts.size()) {
        Slot s;
        s.item = rs->canvas_item_create();
        rs->canvas_item_set_parent(s.item, parent);
        rs->canvas_item_set_use_parent_material(s.item, true);
        rs->canvas_item_set_draw_index(s.item, int(slots.size()));
        slots.push_back(s);
    }
    for (size_t i = 0; i < slots.size(); ++i) {
        Slot &slot = slots[i];
        if (i >= source.parts.size()) {
            if (slot.visible) rs->canvas_item_set_visible(slot.item, false);
            slot.visible = false;
            continue;
        }
        auto &p = source.parts[i];
        if (slot.texture != p.texture || slot.region != p.region || slot.clip != p.clip) {
            rs->canvas_item_clear(slot.item);
            rs->canvas_item_add_texture_rect_region(slot.item, Rect2(Vector2(), p.region.size), p.texture->get_rid(), p.region, Color(1,1,1,1), false, p.clip);
            slot.texture = p.texture;
            slot.region = p.region;
            slot.clip = p.clip;
        }
        const double opacity = p.alpha_from + (p.alpha_to - p.alpha_from) * alpha_weight;
        if (slot.opacity != opacity) {
            rs->canvas_item_set_self_modulate(slot.item, Color(1,1,1,opacity));
            slot.opacity = opacity;
        }
        if (slot.pose != poses[i]) {
            rs->canvas_item_set_transform(slot.item, poses[i]);
            slot.pose = poses[i];
        }
        if (!slot.visible) rs->canvas_item_set_visible(slot.item, true);
        slot.visible = true;
    }
    return true;
}

Array FastKitCanvas::rendered_parts() const {
    Array result;
    if (on_gpu() && active_bank.is_valid()) {
        const auto it = active_bank->frames.find(key(current,following));
        if (it == active_bank->frames.end()) return result;
        for (const auto &p : it->second.parts) {
            Dictionary row;
            row["visible"]=true;
            row["texture"]=p.texture;
            row["region_rect"]=p.region;
            row["transform"]=p.tween && displayed_weight>0 ? p.tween->at(real_t(displayed_weight)) : p.from;
            row["opacity"]=p.alpha_from+(p.alpha_to-p.alpha_from)*displayed_alpha;
            result.push_back(row);
        }
        return result;
    }
    for (const Slot &s : slots) {
        Dictionary row;
        row["visible"] = s.visible;
        row["texture"] = s.visible ? Variant(s.texture) : Variant();
        row["region_rect"] = s.visible ? s.region : Rect2();
        row["transform"] = s.pose;
        row["opacity"] = s.opacity;
        result.push_back(row);
    }
    return result;
}
