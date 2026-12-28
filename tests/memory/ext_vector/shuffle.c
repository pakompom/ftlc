#include "vector.h"

void shuffle(float4 *out, const float4 *input, float scale) {
    static float4 fill = 7.0f;
    struct { float4 factors; int step; } row = {scale, 1};
    out[0] = input->wzyx + input->yzwx * row.factors - input->xxxx;
    out[1] = input->s1032;
    out[1].xy = out[1].yx;
    out[1].zw += out[1].xy;
    float3 t = input->zyx;
    out[2] = t.xyzz;
    out[2].hi = t.xy;
    out[2].yx.x = fill.w;

    // Both lanes must be present when the pair is inserted as one 64-bit lane.
    float4 pair = scale + row.step;
    float4 copy = *input;
    copy.zw = pair.xy;
    // A C comparison yields int, while a stored _Bool broadcasts as a mask.
    _Bool active = scale > 0;
    int4 flags = active;
    out[3] = flags ? copy : *input;

#ifdef INVALID_WRITE
    out[0].xx = input->xy;
#endif
#ifdef INVALID_LANE
    out[0].w = t.w;
#endif
}
