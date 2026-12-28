#include "vector.h"

template<class T> using Pair = T __attribute__((ext_vector_type(2)));
template<int N> using Lanes = float __attribute__((ext_vector_type(N)));
template<int N> using Bytes = float __attribute__((vector_size(N * sizeof(float))));
template<int N> static Lanes<N> twice(Lanes<N> x) { return x + x; }
template<int N> static Bytes<N> twice_bytes(Bytes<N> x) { return x + x; }
using Mask [[clang::ext_vector_type(2)]] = unsigned;

static_assert(sizeof(float3) == 16 && alignof(float3) == 16);
static_assert(sizeof(float4) == 16 && sizeof(Mask) == sizeof(float2));

static float4 plus_one(float4 v) { return v + 1; }

int main(int argc, char **) {
    float4 v = {1, 2, 3, 4};
    float4 out[4];
    shuffle(out, &v, 2.0f * argc);
    if (out[0].x != 7 || out[0].y != 8 || out[0].z != 9 || out[0].w != 2) return 1;
    if (out[1].r != 1 || out[1].g != 2 || out[1].b != 5 || out[1].a != 5) return 2;
    if (out[2].x != 3 || out[2].y != 7 || out[2].z != 3 || out[2].w != 2) return 3;

    // Both the address and the scalar broadcast have side effects.
    int i = 0;
    out[i++].yx += v.even;
    float2 s = ++i;
    if (i != 2 || s.x != 2 || s.y != 2 || out[0].x != 10 || out[0].y != 9) return 4;

    // Extended vector conditions test sign bits, even for unsigned masks.
    Mask m = {1, 0x80000000u};
    Pair<int> bits = m ? 1 : 0;
    if (bits.x || bits.y != 1) return 5;
    int4 mask = {0, 1, -1, -2};
    float4 a = mask ? v : -v;
    if (a.x != -1 || a.y != -2 || a.z != 3 || a.w != 4) return 6;
    float4 b = (v > 2.0f) ? v.yxwz : 0;
    if (b.x || b.y || b.z != 4 || b.w != 3) return 7;

    float4 init(3.0f);
    float4 braces{3.0f};
    constexpr float4 broadcast = 1.5f + 1.5f;
    static_assert(broadcast.w == 3);
    if (init.w != 3 || braces.w != 0 || plus_one(2.0f).w != 3) return 8;

    // Combine rows at single-lane and then double-lane granularity.
    float4 w = v + 4;
    float4 xy = __builtin_shufflevector(v, w, 0, 4, 1, 5);
    float4 zw = __builtin_shufflevector(v, w, 2, 6, 3, 7);
    float4 xz = __builtin_shufflevector(xy, zw, 0, 1, 4, 5);
    float4 yw = __builtin_shufflevector(v, w, 1, 5, 3, 7);
    float4 row = __builtin_shufflevector(xz, yw, 0, 2, 4, 6);
    if (row.x != 1 || row.y != 3 || row.z != 2 || row.w != 4) return 9;

    float2 result = (v.xy = v.yx);
    v.zw = v.wz;
    if (result.x != 2 || result.y != 1 || v.z != 4 || v.w != 3) return 10;
    v.xy = w.zw;
    v.wzyx = v + 1;
    if (v.x != 4 || v.y != 5 || v.z != 9 || v.w != 8) return 11;
    if (out[3].x != 1 || out[3].y != 2 || out[3].z != 3 || out[3].w != 3) return 12;

    // The second vector starts at logical index 3 even with 16-byte storage.
    float3 p = {1, 2, 3}, q = {4, -2, 5};
    float3 cross = p.yzx * q.zxy - p.zxy * q.yzx;
    float3 positive = cross > 0 ? cross * 0.5f : q;
    if (positive.x != 8 || positive.y != 3.5f || positive.z != 5) return 13;
    float3 mix = __builtin_shufflevector(p, q, 2, 3, 5);
    if (mix.x != 3 || mix.y != 4 || mix.z != 5) return 14;
    mix.xy = p.yx;
    if (mix.x != 2 || mix.y != 1 || mix.z != 5) return 15;

    // Padded results and explicit don't-care lanes may use the same patterns.
    float3 tail = w.yzw;
    float4 zip = __builtin_shufflevector(v, w, 0, 4, 1, -1);
    float4 second = __builtin_shufflevector(v, w, 4, 5, 6, 7);
    if (tail.x != 6 || tail.z != 8 || zip.x != 4 || zip.y != 5 || zip.z != 5 || second.w != 8) return 16;

    // Each scalar consumes one vector slot, even when inferring the array bound.
    float4 columns[] = {++i, 4.0f};
    static_assert(sizeof(columns) == 2 * sizeof(float4));
    if (i != 3 || columns[0].w != 3 || columns[1].y != 4) return 17;

    // A bool broadcast is a mask. A scalar in arithmetic still promotes to int.
    int4 enabled = argc > 0, disabled = argc < 0;
    int4 chosen = enabled ? 11 : 99;
    int4 product = chosen * (argc > 0);
    constexpr Mask all = true;
    if (enabled.y != -1 || disabled.x || chosen.z != 11 || product.w != 11 || all.x != ~0u) return 18;

    // Both counts depend on N, but only vector_size measures bytes.
    Lanes<3> rgb = {1, 2, 3};
    Bytes<4> rgba = {1, 2, 3, 4};
    if (twice<3>(rgb).z != 6 || twice_bytes<4>(rgba)[3] != 8) return 19;
}
