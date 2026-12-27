#include <arm_neon.h>

typedef float Vec __attribute__((ext_vector_type(4)));
typedef unsigned Mask __attribute__((vector_size(16)));

#ifdef __cplusplus
extern "C" {
#endif
// The first two vectors share the FP bank with six floats. The ninth
// argument uses a stack slot, followed by padding and a 16-byte vector.
typedef Vec (*Transform)(float32x4_t, float32x2_t, float, float, float, float, float, float, float, Mask, int);
Vec roundtrip(Transform, float32x4_t, float32x2_t, float, float, float, float, float, float, float, Mask, int);
float32x2_t upper(Vec);
#ifdef __cplusplus
}
#endif
