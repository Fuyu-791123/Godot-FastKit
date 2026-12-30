#pragma once
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/worker_thread_pool.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <vector>

namespace godot {
// Stable dense indices until reset. No scene or resource access in workers.
class FastData : public RefCounted {
    GDCLASS(FastData, RefCounted)
    std::vector<float> x, y, vx, vy, phase, rate;
    std::vector<int> insertions;
    struct Step {
        FastData *data;
        float dt;
        bool simd;
    };
    static void integrate(void *ctx, uint32_t block);
protected:
    static void _bind_methods();
public:
    bool reset(const PackedVector2Array &positions, const PackedVector2Array &velocities,
               const PackedFloat32Array &phases, const PackedFloat32Array &rates);
    bool equip(int index, int slot);
    int advance(double delta, bool parallel, bool simd);
    PackedVector2Array positions() const;
    PackedFloat32Array buffer(double time, double scale, int slots, int layer, bool overlay) const;
    String backend() const;
};
}
