#pragma once
#include <godot_cpp/classes/worker_thread_pool.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/variant_internal.hpp>
#include <array>
#include <vector>
#include <unordered_map>

namespace fastkit {
using namespace godot;
struct PartTween {
    int offset;
    Transform2D from, to;
    real_t rotation, delta_rotation, skew, delta_skew;
    Vector2 scale, scale_to;
    bool prepared, constant_basis = false;
    void write_track(float *record) const;
    bool same_basis(const PartTween &other) const;
    Transform2D with_basis(const Transform2D &basis, real_t weight) const;
    PartTween(int index, Transform2D from, Transform2D to);
    Transform2D at(real_t weight) const;
};

}
