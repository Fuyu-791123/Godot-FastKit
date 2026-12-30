#pragma once
#include <memory>
#include <godot_cpp/classes/node2d.hpp>
#include "tween.hpp"
#include <optional>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <unordered_map>
#include <vector>

using namespace godot;

// One actor owns the child canvas items. Actors of the same immutable
// source share a frame bank, never their parent or visibility.
class FastKitCanvas : public RefCounted {
    GDCLASS(FastKitCanvas, RefCounted)
    struct Part {
        Ref<Texture2D> texture;
        Rect2 region;
        Transform2D from;
        std::optional<fastkit::PartTween> tween;
        int axes_from = -1;
        double alpha_from = 1.0, alpha_to = 1.0;
        bool clip = false;
    };
    double displayed_weight = 0, displayed_alpha = 0;
    uint64_t revision = 0, bound_bank = 0, bound_revision = 0;
    struct Page {
        RID material, data;
        int slots=0, used=0;
        ~Page();
    };
    std::vector<std::shared_ptr<Page>> pages;
    std::vector<RID> textures;
    struct Geometry {
        std::shared_ptr<Page> page;
        int layer=0;
        Rect2 bounds;
    };
    struct Frame {
        bool checked_gpu = false;
        std::shared_ptr<Geometry> geometry;
        uint64_t revision = 0;
        std::vector<int> dynamic;
        std::vector<Part> parts;
        // Directly cache recent, exact sample weights of this transition.
        // Different assets, masks and frame revisions never share a cache.
        struct Snapshot {
            double weight = -1.0;
            std::vector<Transform2D> poses;
        };
        std::array<Snapshot,4> samples;
        unsigned last = 0;
    };
    struct Batch {
        RID item, instances, mesh, sheet, parent, material;
        int capacity=0, slots=0;
        PackedFloat32Array buffer;
        ~Batch();
    };
    std::vector<std::unique_ptr<Batch>> batches;
    std::vector<Ref<FastKitCanvas>> hidden;
    bool joined=false, pending_restore=false;
    void restore();
    RID shader, gpu_item, gpu_parent;
    Ref<FastKitCanvas> active_bank;
    int current = -1, following = -1;
    bool blocked = false;
    void build_geometry(Frame &frame);
    void release_gpu();
    struct Slot {
        RID item;
        Ref<Texture2D> texture;
        Rect2 region;
        Transform2D pose;
        double opacity = 1.0;
        bool visible = false, clip = false;
    };
    std::unordered_map<int64_t,Frame> frames;
    std::vector<Slot> slots;
    const GDExtensionPtrBuiltInMethod interpolate;
    static int64_t key(int frame, int next) { return int64_t(frame) * 65536 + next; }
protected:
    static void _bind_methods();
public:
    FastKitCanvas();
    ~FastKitCanvas();
    Dictionary describe(int frame, int next);
    void clear();
    int order(Node2D *root, const Array &actors);
    void enable_gpu(RID id) { shader = id; }
    bool on_gpu() const { return gpu_item.is_valid(); }
    void cpu_feedback(bool active);
    bool prepare(int frame, int next, const Array &parts, const Array &pairs);
    bool display(const Ref<FastKitCanvas> &bank, RID parent, int frame, int next, double weight, double alpha_weight = 0.0);
    Array rendered_parts() const;
    int slot_count() const { return on_gpu() ? 1 : int(slots.size()); }
};
