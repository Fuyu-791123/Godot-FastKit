#include "sprite_pose.hpp"
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/image.hpp>
#include <cstring>
#include <algorithm>

// Expose a prepared page without allocating a CanvasItem per actor.
// Only one texture and one immutable transition per descriptor.
Dictionary FastKitCanvas::describe(int frame, int next) {
    Dictionary result;
    if (frame<0 || frame>65535 || next<0 || next>65535 || !shader.is_valid()) return result;
    auto it=frames.find(key(frame,next));
    if (it==frames.end()) return result;
    auto &f=it->second;
    if (f.parts.empty()) return result;
    auto tex=f.parts.front().texture;
    for (auto &p : f.parts) if (p.texture!=tex) return result;
    if (!f.checked_gpu) {
        f.checked_gpu=true;
        build_geometry(f);
    }
    if (!f.geometry) return result;
    result["material"]=f.geometry->page->material;
    result["layer"]=f.geometry->layer;
    result["slots"]=int(f.parts.size());
    result["texture"]=tex;
    return result;
}

FastKitCanvas::Page::~Page() {
    auto *rs=RenderingServer::get_singleton();
    if (!rs) return;
    if (material.is_valid()) rs->free_rid(material);
    if (data.is_valid()) rs->free_rid(data);
}

void FastKitCanvas::release_gpu() {
    if (!on_gpu()) return;
    if (auto *rs=RenderingServer::get_singleton()) rs->free_rid(gpu_item);
    joined=false;
    textures.clear();
    gpu_item=RID();
    active_bank.unref();
    bound_bank=bound_revision=0;
}

void FastKitCanvas::cpu_feedback(bool active) {
    blocked=active;
    if (!blocked || !on_gpu()) return;
    auto keep=active_bank;
    display(keep,gpu_parent,current,following,displayed_weight,displayed_alpha);
}

// The frame is already filtered and paired by the animation owner. Never
// gather disjoint atlas ranges: even A/B/A must draw in that exact order.
void FastKitCanvas::build_geometry(Frame &source) {
    auto *rs=RenderingServer::get_singleton();
    const int count=int(source.parts.size());
    if (!rs || !count) return;
    int capacity=16;
    while (capacity<count) capacity*=2;
    PackedByteArray bytes;
    if (bytes.resize(capacity*24*sizeof(float))!=OK) return;
    float *data=reinterpret_cast<float *>(bytes.ptrw());
    std::memset(data,0,bytes.size());
    Rect2 bounds;
    for (int i=0;i<count;++i) {
        auto &p=source.parts[i];
        if (p.clip || (p.tween && !p.tween->prepared)) return;
        if (p.texture->get_width()<=0 || p.texture->get_height()<=0) return;
        // The unit quad alone has no useful cull bounds. Enclose the full
        // translation segment, including rotation and signed scale extrema.
        const auto &to=p.tween ? p.tween->to : p.from;
        const auto extent=p.region.size.abs();
        const float radius=extent.x*std::max(p.from[0].length(),to[0].length())
                + extent.y*std::max(p.from[1].length(),to[1].length()) + 1.f;
        Rect2 sweep(p.from.get_origin(),Vector2());
        sweep=sweep.expand(to.get_origin()).grow(radius);
        bounds=i==0 ? sweep : bounds.merge(sweep);
        auto *d=data+24*i;
        for (int k=0;k<3;++k) {
            d[2*k]=p.from[k].x;
            d[2*k+1]=p.from[k].y;
        }
        d[6]=p.region.size.x; d[7]=p.region.size.y;
        if (p.tween) p.tween->write_track(d);
        d[20]=p.region.position.x; d[21]=p.region.position.y;
        d[22]=1.f/p.texture->get_width(); d[23]=1.f/p.texture->get_height();
    }
    auto g=std::make_shared<Geometry>();
    g->bounds=bounds;
    // Actors with different clocks share the same material. Let the canvas
    // renderer join adjacent rects without sorting or crossing other draws.
    constexpr int layers=128;
    for (auto &page : pages) {
        if (page->slots==capacity && page->used<layers) {
            g->page=page;
            break;
        }
    }
    if (!g->page) {
        auto page=std::make_shared<Page>();
        auto empty=Image::create_empty(6,capacity,false,Image::FORMAT_RGBAF);
        TypedArray<Ref<Image>> stack;
        stack.resize(layers);
        stack.fill(empty);
        page->data=rs->texture_2d_layered_create(stack,RenderingServer::TEXTURE_LAYERED_2D_ARRAY);
        if (!page->data.is_valid()) return;
        page->slots=capacity;
        page->material=rs->material_create();
        rs->material_set_shader(page->material,shader);
        rs->material_set_param(page->material,"tracks",page->data);
        g->page=page;
        pages.push_back(page);
    }
    auto image=Image::create_from_data(6,capacity,false,Image::FORMAT_RGBAF,bytes);
    if (image.is_null()) return;
    g->layer=g->page->used++;
    rs->texture_2d_update(g->page->data,image,g->layer);
    source.geometry=std::move(g);
}
