#include "fast_data.hpp"
#include <algorithm>
#include <cmath>
#if defined(__SSE2__)
#include <emmintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#endif
using namespace godot;

namespace {
constexpr size_t BLOCK = 1024;
void axpy(float *p, const float *v, float dt, size_t n, bool simd) {
    size_t i = 0;
    if (simd) {
#if defined(__SSE2__)
        const auto t = _mm_set1_ps(dt);
        for (; i + 4 <= n; i += 4)
            _mm_storeu_ps(p+i, _mm_add_ps(_mm_loadu_ps(p+i), _mm_mul_ps(_mm_loadu_ps(v+i), t)));
#elif defined(__ARM_NEON)
        for (; i + 4 <= n; i += 4)
            vst1q_f32(p+i, vaddq_f32(vld1q_f32(p+i), vmulq_n_f32(vld1q_f32(v+i), dt)));
#endif
    }
    for (; i < n; ++i) p[i] += v[i]*dt;
}
}

String FastData::backend() const {
#if defined(__SSE2__)
    return "SSE2";
#elif defined(__ARM_NEON)
    return "NEON";
#else
    return "scalar";
#endif
}

void FastData::_bind_methods() {
    ClassDB::bind_method(D_METHOD("reset","positions","velocities","phases","rates"), &FastData::reset);
    ClassDB::bind_method(D_METHOD("equip","index","slot"), &FastData::equip);
    ClassDB::bind_method(D_METHOD("advance","delta","parallel","simd"), &FastData::advance);
    ClassDB::bind_method(D_METHOD("positions"), &FastData::positions);
    ClassDB::bind_method(D_METHOD("buffer","time","scale","slots","layer","overlay"), &FastData::buffer, DEFVAL(false));
    ClassDB::bind_method(D_METHOD("backend"), &FastData::backend);
}

bool FastData::reset(const PackedVector2Array &p, const PackedVector2Array &v,
                     const PackedFloat32Array &a, const PackedFloat32Array &r) {
    const auto n = p.size();
    if (n != v.size() || n != a.size() || n != r.size() || n > 10000000) return false;
    insertions.assign(n, -1);
    for (auto *column : {&x,&y,&vx,&vy,&phase,&rate}) column->resize(n);
    for (int i=0; i<n; ++i) {
        x[i]=p[i].x; y[i]=p[i].y; vx[i]=v[i].x; vy[i]=v[i].y;
        phase[i]=a[i]; rate[i]=r[i];
    }
    return true;
}

bool FastData::equip(int index, int slot) {
    if (index < 0 || size_t(index)>=x.size() || slot < -1 || slot > 256) return false;
    insertions[index]=slot;
    return true;
}

void FastData::integrate(void *ctx, uint32_t block) {
    auto &job = *static_cast<Step *>(ctx);
    auto &d = *job.data;
    const size_t i = block * BLOCK, n = std::min(BLOCK, d.x.size()-i);
    axpy(d.x.data()+i, d.vx.data()+i, job.dt, n, job.simd);
    axpy(d.y.data()+i, d.vy.data()+i, job.dt, n, job.simd);
}

int FastData::advance(double delta, bool parallel, bool simd) {
    Step job{this, float(delta), simd};
    const int count = int((x.size()+BLOCK-1)/BLOCK);
    auto *pool = WorkerThreadPool::get_singleton();
    if (parallel && pool && count>1) {
        auto id = pool->add_native_group_task(&integrate, &job, count, std::min(count, 12), false, "FastData motion");
        if (id>=0) {
            pool->wait_for_group_task_completion(id);
            return count;
        }
    }
    for (int i=0; i<count; ++i) integrate(&job,i);
    return count ? 1 : 0;
}

PackedVector2Array FastData::positions() const {
    PackedVector2Array out;
    out.resize(x.size());
    auto *p = out.ptrw();
    for (size_t i=0; i<x.size(); ++i) p[i]=Vector2(x[i],y[i]);
    return out;
}

// MultiMesh TRANSFORM_2D + custom data. Split the phase before half precision transport.
PackedFloat32Array FastData::buffer(double time, double scale, int slots, int layer, bool overlay) const {
    PackedFloat32Array out;
    if (slots<1 || slots>256 || layer<0 || layer>=128 || out.resize(x.size()*12)!=OK) return out;
    float *dst = out.ptrw();
    for (size_t i=0; i<x.size(); ++i, dst+=12) {
        dst[0]=dst[5]=float(scale);
        dst[1]=dst[2]=dst[4]=dst[6]=0;
        dst[3]=x[i]; dst[7]=y[i];
        const float w = float(0.5 + 0.5 * std::sin(time*rate[i]+phase[i]))*1024.f;
        dst[8]=std::floor(w); dst[9]=float(slots+2);
        if (overlay && insertions[i]>=0) {
            if (insertions[i]>slots) return PackedFloat32Array();
            dst[9]=-float(insertions[i]+3);
        }
        dst[10]=float(layer); dst[11]=w-dst[8];
    }
    return out;
}
