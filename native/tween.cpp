#include "tween.hpp"
#include <algorithm>
#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <cmath>
#include <cstring>

namespace fastkit {
// Factor out the two decompositions and the angular deltas from the
// original interpolation. Both decomposition and recomposition use the
// engine's own real_t precision and trigonometric routines.
namespace {
struct TransformOps {
    GDExtensionPtrBuiltInMethod rotation = internal::get_builtin_method(GDEXTENSION_VARIANT_TYPE_TRANSFORM2D, "get_rotation", 466405837);
    GDExtensionPtrBuiltInMethod scale = internal::get_builtin_method(GDEXTENSION_VARIANT_TYPE_TRANSFORM2D, "get_scale", 2428350749);
    GDExtensionPtrBuiltInMethod skew = internal::get_builtin_method(GDEXTENSION_VARIANT_TYPE_TRANSFORM2D, "get_skew", 466405837);
    GDExtensionPtrConstructor compose = gdextension_interface::variant_get_ptr_constructor(GDEXTENSION_VARIANT_TYPE_TRANSFORM2D, 3);
};
const TransformOps &ops() {
    static const TransformOps functions;
    return functions;
}
real_t read_angle(GDExtensionPtrBuiltInMethod method, Transform2D &t) {
    double result = 0;
    method(&t, nullptr, &result, 0);
    return real_t(result);
}
}

PartTween::PartTween(int index, Transform2D a, Transform2D b) : offset(index), from(a), to(b) {
    const auto &fn = ops();
    prepared = fn.rotation && fn.scale && fn.skew && fn.compose;
    if (!prepared) return;
    rotation = read_angle(fn.rotation, a);
    skew = read_angle(fn.skew, a);
    delta_rotation = Math::angle_difference(rotation, read_angle(fn.rotation, b));
    delta_skew = Math::angle_difference(skew, read_angle(fn.skew, b));
    fn.scale(&a, nullptr, &scale, 0);
    fn.scale(&b, nullptr, &scale_to, 0);
    if (delta_rotation == 0 && delta_skew == 0 && scale == scale_to) {
        // Even a translation-only tween uses the engine's recomposed axes.
        // Keep the authored zero-weight matrix separately in Frame/Part.
        Transform2D exact = at(0);
        from[0] = exact[0];
        from[1] = exact[1];
        constant_basis = true;
    }
}

bool PartTween::same_basis(const PartTween &other) const {
    return prepared && other.prepared && rotation == other.rotation && skew == other.skew &&
        delta_rotation == other.delta_rotation && delta_skew == other.delta_skew &&
        scale == other.scale && scale_to == other.scale_to;
}

Transform2D PartTween::with_basis(const Transform2D &basis, real_t w) const {
    return Transform2D(basis[0], basis[1], from.get_origin().lerp(to.get_origin(), w));
}

Transform2D PartTween::at(real_t w) const {
    if (constant_basis) return with_basis(from,w);
    const double angle = rotation + delta_rotation * w;
    const double tilt = skew + delta_skew * w;
    const Vector2 stretch = scale.lerp(scale_to, w);
    const Vector2 pos = from.get_origin().lerp(to.get_origin(), w);
    const void *args[4] = {&angle, &stretch, &tilt, &pos};
    Transform2D result;
    ops().compose(&result, args);
    return result;
}

void PartTween::write_track(float *p) const {
    Vector2 delta = to.get_origin() - from.get_origin();
    p[8] = delta.x; p[9] = delta.y;
    p[10] = constant_basis ? 2.f : 1.f;
    if (constant_basis) {
        p[12]=from[0].x; p[13]=from[0].y;
        p[14]=from[1].x; p[15]=from[1].y;
    } else {
        p[12]=rotation; p[13]=skew;
        p[14]=delta_rotation; p[15]=delta_skew;
        p[16]=scale.x; p[17]=scale.y;
        p[18]=scale_to.x-scale.x; p[19]=scale_to.y-scale.y;
    }
}

}
