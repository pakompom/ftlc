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

typedef struct { float32x4_t v; } Row;
typedef struct { float32x2_t a, b; } Halves;
// Five registers are occupied before the last tuple. All four of its
// vectors must spill together, and all four results travel in q0..q3.
float32x4x4_t rows(Row, Halves, float64x2x2_t, float32x4x4_t, float);

typedef float Single __attribute__((vector_size(4)));
typedef double Wide __attribute__((vector_size(32)));
typedef struct { int tag; Wide data; } Block;
Single shift(Single, int);
Wide update(Wide, const Block *);
#ifdef __cplusplus
}
#endif
