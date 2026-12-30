#include "sprite_pose.hpp"
#include <godot_cpp/classes/rendering_server.hpp>
#include <algorithm>
#include <cmath>

FastKitCanvas::Batch::~Batch() {
    if (auto *rs=RenderingServer::get_singleton()) {
        if (item.is_valid()) rs->free_rid(item);
        if (instances.is_valid()) rs->free_rid(instances);
        if (mesh.is_valid()) rs->free_rid(mesh);
    }
}

void FastKitCanvas::restore() {
    auto *rs=RenderingServer::get_singleton();
    for (auto &a : hidden) if (a->joined) {
        a->joined=false;
        if (rs && a->on_gpu()) rs->canvas_item_set_visible(a->gpu_item,true);
    }
    hidden.clear();
}

// Only collapse uninterrupted sibling spans. A different depth within
// the span is already sorted by Godot. Unknown siblings break every run.
int FastKitCanvas::order(Node2D *root,const Array &actors) {
    auto *rs=RenderingServer::get_singleton();
    if (!rs) return 0;
    auto previous=std::move(hidden);
    hidden.clear();
    hidden.reserve(previous.size());
    for (auto &a : previous) a->pending_restore=a->joined;
    struct Entry {
        Node2D *actor=nullptr;
        Ref<FastKitCanvas> canvas;
        Geometry *geometry=nullptr;
    };
    size_t used=0;
    std::vector<Entry> rows(root ? root->get_child_count() : 0);
    if (root && actors.size()>=3 && !root->is_y_sort_enabled()) {
        static const StringName canvas("_canvas");
        for (int i=0;i<actors.size();++i) {
            Node2D *a=Object::cast_to<Node2D>(actors[i]);
            if (!a || a->get_parent()!=root || a->get_child_count()!=0 || !a->is_visible() ||
                    a->get_modulate()!=Color(1,1,1,1) || !a->is_z_relative() || a->is_set_as_top_level() ||
                    static_cast<Object *>(a->get("material"))!=nullptr || a->get_use_parent_material() || a->get_transform().determinant()==0) continue;
            Ref<FastKitCanvas> c=a->get(canvas);
            if (c.is_null() || c.ptr()==this || !c->on_gpu() || c->textures.empty() || c->active_bank.is_null()) continue;
            if (!std::all_of(c->textures.begin(),c->textures.end(),[&](RID x){return x==c->textures.front();})) continue;
            auto it=c->active_bank->frames.find(key(c->current,c->following));
            if (it==c->active_bank->frames.end() || !it->second.geometry) continue;
            const int idx=a->get_index();
            if (size_t(idx)<rows.size()) rows[idx]={a,c,it->second.geometry.get()};
        }
    }
    std::unordered_map<int,std::vector<Entry*>> lanes;
    auto flush=[&](std::vector<Entry*> &lane) {
        const int n=int(lane.size());
        if (n>=3) {
            auto *head=lane.front();
            auto &page=*head->geometry->page;
            if (used==batches.size()) batches.push_back(std::make_unique<Batch>());
            auto &b=*batches[used++];
            if (!b.item.is_valid()) {
                b.item=rs->canvas_item_create();
                b.instances=rs->multimesh_create();
            }
            if (b.slots!=page.slots) {
                if (b.mesh.is_valid()) {
                    rs->multimesh_set_mesh(b.instances,RID());
                    rs->free_rid(b.mesh);
                }
                b.mesh=rs->mesh_create();
                b.slots=page.slots;
                PackedVector2Array vertices,uv;
                PackedInt32Array indices;
                for (int j=0;j<b.slots;++j) {
                    for (int k=0;k<4;++k) {
                        vertices.push_back(Vector2(k>=2,k==1 || k==2));
                        uv.push_back(Vector2(j,0));
                    }
                    for (int k : {0,1,2,0,2,3}) indices.push_back(j*4+k);
                }
                Array arrays;
                arrays.resize(RenderingServer::ARRAY_MAX);
                arrays[RenderingServer::ARRAY_VERTEX]=vertices;
                arrays[RenderingServer::ARRAY_TEX_UV]=uv;
                arrays[RenderingServer::ARRAY_INDEX]=indices;
                rs->mesh_add_surface_from_arrays(b.mesh,RenderingServer::PRIMITIVE_TRIANGLES,arrays);
                rs->multimesh_set_mesh(b.instances,b.mesh);
            }
            if (n>b.capacity) {
                b.capacity=1;
                while (b.capacity<n) b.capacity*=2;
                rs->multimesh_allocate_data(b.instances,b.capacity,RenderingServer::MULTIMESH_TRANSFORM_2D,false,true);
                b.buffer.resize(12*b.capacity);
                b.buffer.fill(0);
            }
            float *dst=b.buffer.ptrw();
            Rect2 bounds;
            for (int j=0;j<n;++j) {
                auto &row=*lane[j];
                auto &c=row.canvas;
                Transform2D m=row.actor->get_transform();
                Rect2 rect=m.xform(row.geometry->bounds);
                bounds=j==0 ? rect : bounds.merge(rect);
                dst[0]=m[0].x;dst[1]=m[1].x;dst[2]=0;dst[3]=m[2].x;
                dst[4]=m[0].y;dst[5]=m[1].y;dst[6]=0;dst[7]=m[2].y;
                // Compatibility can round INSTANCE_CUSTOM to half precision.
                // Split time into an exact 10-bit prefix and a small residual.
                // Never pack slot count and layer into a single large float.
                float sample=float(c->displayed_weight)*1024.f;
                dst[8]=std::floor(sample);
                dst[9]=float(c->textures.size()+2);
                dst[10]=float(row.geometry->layer);
                dst[11]=sample-dst[8];
                dst+=12;
                if (!c->joined) rs->canvas_item_set_visible(c->gpu_item,false);
                c->pending_restore=false;
                c->joined=true;
                hidden.push_back(c);
            }
            auto &owner=head->canvas;
            if (b.parent!=owner->gpu_parent) {
                b.parent=owner->gpu_parent;
                rs->canvas_item_set_parent(b.item,b.parent);
            }
            rs->canvas_item_set_transform(b.item,head->actor->get_transform().affine_inverse());
            rs->canvas_item_set_custom_rect(b.item,true,bounds);
            rs->multimesh_set_buffer(b.instances,b.buffer);
            rs->multimesh_set_visible_instances(b.instances,n);
            if (b.sheet!=owner->textures[0]) {
                b.sheet=owner->textures[0];
                rs->canvas_item_clear(b.item);
                rs->canvas_item_add_multimesh(b.item,b.instances,b.sheet);
            }
            if (b.material!=page.material) {
                b.material=page.material;
                rs->canvas_item_set_material(b.item,b.material);
            }
            rs->canvas_item_set_visible(b.item,true);
        }
        lane.clear();
    };
    for (auto &r : rows) {
        if (!r.actor) {
            for (auto &entry : lanes) if (!entry.second.empty()) flush(entry.second);
            continue;
        }
        auto &lane=lanes[r.actor->get_z_index()];
        if (!lane.empty() && (lane.front()->geometry->page!=r.geometry->page ||
                lane.front()->canvas->textures[0]!=r.canvas->textures[0])) flush(lane);
        lane.push_back(&r);
    }
    for (auto &entry : lanes) flush(entry.second);
    for (size_t i=used;i<batches.size();++i) rs->canvas_item_set_visible(batches[i]->item,false);
    for (auto &a : previous) if (a->pending_restore) {
        if (a->on_gpu()) rs->canvas_item_set_visible(a->gpu_item,true);
        a->joined=a->pending_restore=false;
    }
    return int(hidden.size());
}
