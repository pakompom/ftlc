#include "vector.h"

template<class T> using Pair = T __attribute__((ext_vector_type(2)));
using Mask [[clang::ext_vector_type(2)]] = unsigned;

static_assert(sizeof(float3) == 16 && alignof(float3) == 16);
static_assert(sizeof(float4) == 16 && sizeof(Mask) == sizeof(float2));

static float4 plus_one(float4 v) { return v + 1; }

int main(int argc, char **) {
    float4 v = {1, 2, 3, 4};
    float4 out[3];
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
    if (init.w != 3 || braces.w != 0 || plus_one(2.0f).w != 3) return 8;
}
