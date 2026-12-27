#ifndef VECTOR_H
#define VECTOR_H

typedef float float2 __attribute__((ext_vector_type(2)));
typedef float float3 __attribute__((ext_vector_type(3)));
typedef float float4 __attribute__((ext_vector_type(4)));
typedef int int4 __attribute__((ext_vector_type(4)));

#ifdef __cplusplus
extern "C"
#endif
void shuffle(float4 *out, const float4 *input, float scale);

#endif
