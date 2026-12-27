// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

//@section-c arm_neon.h
#if defined(__aarch64__)
#include <stdint.h>

// Use the same 16-byte objects and unaligned vector moves as the other
// intrinsic headers. Operation encodings leave Rd, Rn and (for binary
// operations) Rm empty for the register allocator.
void __builtin_ftl_vmov(void*, const void*);
void __builtin_ftl_vnop1(long, void*, const void*);
void __builtin_ftl_vnop2(long, void*, const void*, const void*);
unsigned long __builtin_ftl_vnred(long, const void*);
void __builtin_ftl_vsplat(long, void*, long);
void __builtin_ftl_vsplatf(long, void*, double);

#define __FTLN_TYPE(S, V, T, N, SPLAT) \
  typedef struct V { _Alignas(16) T __ftl_v[N]; } V; \
  inline V vld1q_##S(const T* p) { V r; __builtin_ftl_vmov(&r, p); return r; } \
  inline void vst1q_##S(T* p, V a) { __builtin_ftl_vmov(p, &a); } \
  inline V vdupq_n_##S(T x) { V r; SPLAT(N, &r, x); return r; } \
  inline T vgetq_lane_##S(V a, int lane) { return a.__ftl_v[lane]; }
__FTLN_TYPE(u8, uint8x16_t, uint8_t, 16, __builtin_ftl_vsplat)
__FTLN_TYPE(s8, int8x16_t, int8_t, 16, __builtin_ftl_vsplat)
__FTLN_TYPE(u16, uint16x8_t, uint16_t, 8, __builtin_ftl_vsplat)
__FTLN_TYPE(s16, int16x8_t, int16_t, 8, __builtin_ftl_vsplat)
__FTLN_TYPE(u32, uint32x4_t, uint32_t, 4, __builtin_ftl_vsplat)
__FTLN_TYPE(s32, int32x4_t, int32_t, 4, __builtin_ftl_vsplat)
__FTLN_TYPE(u64, uint64x2_t, uint64_t, 2, __builtin_ftl_vsplat)
__FTLN_TYPE(s64, int64x2_t, int64_t, 2, __builtin_ftl_vsplat)
__FTLN_TYPE(f32, float32x4_t, float, 4, __builtin_ftl_vsplatf)
__FTLN_TYPE(f64, float64x2_t, double, 2, __builtin_ftl_vsplatf)
#undef __FTLN_TYPE

#define __FTLN_BIN(name, R, V, enc) \
  inline R name(V a, V b) { R r; __builtin_ftl_vnop2(enc, &r, &a, &b); return r; }
#define __FTLN_INT(S, V, U, T, size, sum) \
  __FTLN_BIN(vaddq_##S, V, V, 0x4E208400L | size) \
  __FTLN_BIN(vsubq_##S, V, V, 0x6E208400L | size) \
  __FTLN_BIN(vceqq_##S, U, V, 0x6E208C00L | size) \
  __FTLN_BIN(vandq_##S, V, V, 0x4E201C00L) \
  __FTLN_BIN(vorrq_##S, V, V, 0x4EA01C00L) \
  __FTLN_BIN(veorq_##S, V, V, 0x6E201C00L) \
  inline T vaddvq_##S(V a) { return (T)__builtin_ftl_vnred(sum, &a); }
#define __FTLN_PAIR(bits, lanes, size, sum) \
  __FTLN_INT(u##bits, uint##bits##x##lanes##_t, uint##bits##x##lanes##_t, uint##bits##_t, size, sum) \
  __FTLN_INT(s##bits, int##bits##x##lanes##_t, uint##bits##x##lanes##_t, int##bits##_t, size, sum)
__FTLN_PAIR(8, 16, 0, 0x4E31B800L)
__FTLN_PAIR(16, 8, 1L << 22, 0x4E71B800L)
__FTLN_PAIR(32, 4, 2L << 22, 0x4EB1B800L)
__FTLN_PAIR(64, 2, 3L << 22, 0x5EF1B800L)
#undef __FTLN_PAIR
#undef __FTLN_INT

#define __FTLN_ARITH(S, V, T, size, sign) \
  __FTLN_BIN(vmulq_##S, V, V, 0x4E209C00L | size) \
  __FTLN_BIN(vminq_##S, V, V, 0x4E206C00L | size | sign) \
  __FTLN_BIN(vmaxq_##S, V, V, 0x4E206400L | size | sign) \
  inline T vaddlvq_##S(V a) { return (T)__builtin_ftl_vnred(0x4E303800L | size | sign, &a); }
__FTLN_ARITH(u8, uint8x16_t, uint16_t, 0, 1L << 29)
__FTLN_ARITH(s8, int8x16_t, int16_t, 0, 0)
__FTLN_ARITH(u16, uint16x8_t, uint32_t, 1L << 22, 1L << 29)
__FTLN_ARITH(s16, int16x8_t, int32_t, 1L << 22, 0)
__FTLN_ARITH(u32, uint32x4_t, uint64_t, 2L << 22, 1L << 29)
__FTLN_ARITH(s32, int32x4_t, int64_t, 2L << 22, 0)
#undef __FTLN_ARITH

#define __FTLN_FLOAT(S, V, size) \
  __FTLN_BIN(vaddq_##S, V, V, 0x4E20D400L | size) \
  __FTLN_BIN(vsubq_##S, V, V, 0x4EA0D400L | size) \
  __FTLN_BIN(vmulq_##S, V, V, 0x6E20DC00L | size) \
  __FTLN_BIN(vdivq_##S, V, V, 0x6E20FC00L | size)
__FTLN_FLOAT(f32, float32x4_t, 0)
__FTLN_FLOAT(f64, float64x2_t, 1L << 22)
#undef __FTLN_FLOAT
#undef __FTLN_BIN

inline uint8x16_t vcntq_u8(uint8x16_t a) {
    uint8x16_t r;
    __builtin_ftl_vnop1(0x4E205800L, &r, &a);
    return r;
}
#define __FTLN_CAST(S, V) \
  inline V vreinterpretq_##S##_u8(uint8x16_t a) { V r; __builtin_ftl_vmov(&r, &a); return r; } \
  inline uint8x16_t vreinterpretq_u8_##S(V a) { uint8x16_t r; __builtin_ftl_vmov(&r, &a); return r; }
__FTLN_CAST(s8, int8x16_t)
__FTLN_CAST(u16, uint16x8_t)
__FTLN_CAST(s16, int16x8_t)
__FTLN_CAST(u32, uint32x4_t)
__FTLN_CAST(s32, int32x4_t)
__FTLN_CAST(u64, uint64x2_t)
__FTLN_CAST(s64, int64x2_t)
__FTLN_CAST(f32, float32x4_t)
__FTLN_CAST(f64, float64x2_t)
#undef __FTLN_CAST
#endif
