// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

//@section-c arm_neon.h
#if defined(__aarch64__)
#include <stdint.h>

// Width-specific moves handle unaligned data. Instruction encodings have
// empty register fields. For destructive instructions (FMLA, FMLS, BSL,
// INS) the first operand initializes Rd.
void __builtin_ftl_vmov(void*, const void*);
void __builtin_ftl_vmovd(void*, const void*);
float __builtin_ftl_vnredf(long, const void*);
double __builtin_ftl_vnredd(long, const void*);
unsigned long __builtin_ftl_vnred(long, const void*);

// In C++ share the prelude's <stdfloat> aliases with <cmath>.
#ifndef __cplusplus
typedef float float32_t;
typedef double float64_t;
#endif

#define __FTLN_TYPE(S, V, T, N, SPLAT) \
  typedef struct V { _Alignas(16) T __ftl_v[N]; } V; \
  inline V vld1q_##S(const T* p) { V r; __builtin_ftl_vmov(&r, p); return r; } \
  inline void vst1q_##S(T* p, V a) { __builtin_ftl_vmov(p, &a); } \
  inline V vdupq_n_##S(T x) { V r; SPLAT(sizeof(T), &r, x); return r; } \
  inline V vmovq_n_##S(T x) { return vdupq_n_##S(x); }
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

// Interleaved groups are arrays in memory, but register tuples in LDn/STn.
void __builtin_ftl_vnld(long, long, void*, const void*);
void __builtin_ftl_vnst(long, long, void*, const void*);
#define __FTLN_GROUP(n, S, V, T) \
  typedef struct V##x##n##_t { V##_t val[n]; } V##x##n##_t; \
  inline V##x##n##_t vld##n##q_##S(const T* p) { \
    V##x##n##_t a; __builtin_ftl_vnld(n, sizeof(T), &a, p); return a; \
  } \
  inline void vst##n##q_##S(T* p, V##x##n##_t a) { __builtin_ftl_vnst(n, sizeof(T), p, &a); }
#define __FTLN_GROUPS(S, V, T) __FTLN_GROUP(2, S, V, T) __FTLN_GROUP(3, S, V, T) __FTLN_GROUP(4, S, V, T)
__FTLN_GROUPS(f32, float32x4, float)
__FTLN_GROUPS(f64, float64x2, double)
__FTLN_GROUPS(u8, uint8x16, uint8_t)
__FTLN_GROUPS(s8, int8x16, int8_t)
__FTLN_GROUPS(u16, uint16x8, uint16_t)
__FTLN_GROUPS(s16, int16x8, int16_t)
__FTLN_GROUPS(u32, uint32x4, uint32_t)
__FTLN_GROUPS(s32, int32x4, int32_t)
__FTLN_GROUPS(u64, uint64x2, uint64_t)
__FTLN_GROUPS(s64, int64x2, int64_t)
#undef __FTLN_GROUPS
#undef __FTLN_GROUP

#define __FTLN_UN(name, R, V, enc) \
  inline R name(V a) { R r; __builtin_ftl_vnop1(enc, &r, &a); return r; }
#define __FTLN_BIN(name, R, V, enc) \
  inline R name(V a, V b) { R r; __builtin_ftl_vnop2(enc, &r, &a, &b); return r; }
#define __FTLN_ACC(name, V, A, enc) \
  inline V name(A a, V b, V c) { V r; __builtin_ftl_vnop3(enc, &r, &a, &b, &c); return r; }
#define __FTLN_CMP(S, V, U, eq, gt, ge) \
  __FTLN_BIN(vceqq_##S, U, V, eq) \
  __FTLN_BIN(vcgtq_##S, U, V, gt) \
  __FTLN_BIN(vcgeq_##S, U, V, ge) \
  inline U vcltq_##S(V a, V b) { return vcgtq_##S(b, a); } \
  inline U vcleq_##S(V a, V b) { return vcgeq_##S(b, a); }
#define __FTLN_PERMUTE(S, V, U, size) \
  __FTLN_ACC(vbslq_##S, V, U, 0x6E601C00L) \
  __FTLN_BIN(vzip1q_##S, V, V, 0x4E003800L | size) \
  __FTLN_BIN(vzip2q_##S, V, V, 0x4E007800L | size) \
  __FTLN_BIN(vuzp1q_##S, V, V, 0x4E001800L | size) \
  __FTLN_BIN(vuzp2q_##S, V, V, 0x4E005800L | size) \
  __FTLN_BIN(vtrn1q_##S, V, V, 0x4E002800L | size) \
  __FTLN_BIN(vtrn2q_##S, V, V, 0x4E006800L | size)

// The U bit selects unsigned arithmetic and comparisons. Integer sums
// across two 64-bit lanes use ADDP instead of ADDV.
#define __FTLN_INT(S, V, U, T, size, uns, sum) \
  __FTLN_PERMUTE(S, V, U, size) \
  __FTLN_CMP(S, V, U, 0x6E208C00L | size, 0x4E203400L | size | uns, 0x4E203C00L | size | uns) \
  __FTLN_BIN(vaddq_##S, V, V, 0x4E208400L | size) \
  __FTLN_BIN(vpaddq_##S, V, V, 0x4E20BC00L | size) \
  __FTLN_BIN(vsubq_##S, V, V, 0x6E208400L | size) \
  __FTLN_BIN(vqaddq_##S, V, V, 0x4E200C00L | size | uns) \
  __FTLN_BIN(vqsubq_##S, V, V, 0x4E202C00L | size | uns) \
  __FTLN_BIN(vandq_##S, V, V, 0x4E201C00L) \
  __FTLN_BIN(vorrq_##S, V, V, 0x4EA01C00L) \
  __FTLN_BIN(veorq_##S, V, V, 0x6E201C00L) \
  __FTLN_BIN(vbicq_##S, V, V, 0x4E601C00L) \
  inline T vaddvq_##S(V a) { return (T)__builtin_ftl_vnred(sum, &a); }
#define __FTLN_PAIR(bits, lanes, size, sum) \
  __FTLN_INT(u##bits, uint##bits##x##lanes##_t, uint##bits##x##lanes##_t, uint##bits##_t, size, 1L << 29, sum) \
  __FTLN_INT(s##bits, int##bits##x##lanes##_t, uint##bits##x##lanes##_t, int##bits##_t, size, 0, sum)
__FTLN_PAIR(8, 16, 0, 0x4E31B800L)
__FTLN_PAIR(16, 8, 1L << 22, 0x4E71B800L)
__FTLN_PAIR(32, 4, 2L << 22, 0x4EB1B800L)
__FTLN_PAIR(64, 2, 3L << 22, 0x5EF1B800L)
#undef __FTLN_PAIR
#undef __FTLN_INT

#define __FTLN_ARITH(S, V, T, W, size, uns) \
  __FTLN_UN(vmvnq_##S, V, V, 0x6E205800L) \
  __FTLN_UN(vrev64q_##S, V, V, 0x4E200800L | size) \
  __FTLN_BIN(vmulq_##S, V, V, 0x4E209C00L | size) \
  __FTLN_BIN(vminq_##S, V, V, 0x4E206C00L | size | uns) \
  __FTLN_BIN(vmaxq_##S, V, V, 0x4E206400L | size | uns) \
  inline T vminvq_##S(V a) { return (T)__builtin_ftl_vnred(0x4E31A800L | size | uns, &a); } \
  inline T vmaxvq_##S(V a) { return (T)__builtin_ftl_vnred(0x4E30A800L | size | uns, &a); } \
  inline W vaddlvq_##S(V a) { return (W)__builtin_ftl_vnred(0x4E303800L | size | uns, &a); }
__FTLN_ARITH(u8, uint8x16_t, uint8_t, uint16_t, 0, 1L << 29)
__FTLN_ARITH(s8, int8x16_t, int8_t, int16_t, 0, 0)
__FTLN_ARITH(u16, uint16x8_t, uint16_t, uint32_t, 1L << 22, 1L << 29)
__FTLN_ARITH(s16, int16x8_t, int16_t, int32_t, 1L << 22, 0)
__FTLN_ARITH(u32, uint32x4_t, uint32_t, uint64_t, 2L << 22, 1L << 29)
__FTLN_ARITH(s32, int32x4_t, int32_t, int64_t, 2L << 22, 0)
#undef __FTLN_ARITH
__FTLN_UN(vcntq_u8, uint8x16_t, uint8x16_t, 0x4E205800L)
__FTLN_BIN(vqtbl1q_u8, uint8x16_t, uint8x16_t, 0x4E000000L)

// FP arithmetic has one precision bit. Permutations use a two-bit
// element size like integer instructions, even for floating-point data.
#define __FTLN_FLOAT(S, V, U, T, size) \
  __FTLN_PERMUTE(S, V, U, (2L << 22) | size) \
  __FTLN_CMP(S, V, U, 0x4E20E400L | size, 0x6EA0E400L | size, 0x6E20E400L | size) \
  __FTLN_BIN(vaddq_##S, V, V, 0x4E20D400L | size) \
  __FTLN_BIN(vsubq_##S, V, V, 0x4EA0D400L | size) \
  __FTLN_BIN(vmulq_##S, V, V, 0x6E20DC00L | size) \
  __FTLN_BIN(vdivq_##S, V, V, 0x6E20FC00L | size) \
  __FTLN_BIN(vminq_##S, V, V, 0x4EA0F400L | size) \
  __FTLN_BIN(vmaxq_##S, V, V, 0x4E20F400L | size) \
  __FTLN_BIN(vminnmq_##S, V, V, 0x4EA0C400L | size) \
  __FTLN_BIN(vmaxnmq_##S, V, V, 0x4E20C400L | size) \
  __FTLN_UN(vabsq_##S, V, V, 0x4EA0F800L | size) \
  __FTLN_UN(vnegq_##S, V, V, 0x6EA0F800L | size) \
  __FTLN_UN(vsqrtq_##S, V, V, 0x6EA1F800L | size) \
  __FTLN_UN(vrecpeq_##S, V, V, 0x4EA1D800L | size) \
  __FTLN_BIN(vrecpsq_##S, V, V, 0x4E20FC00L | size) \
  __FTLN_UN(vrsqrteq_##S, V, V, 0x6EA1D800L | size) \
  __FTLN_BIN(vrsqrtsq_##S, V, V, 0x4EA0FC00L | size) \
  __FTLN_UN(vrndq_##S, V, V, 0x4EA19800L | size) \
  __FTLN_UN(vrndnq_##S, V, V, 0x4E218800L | size) \
  __FTLN_UN(vrndmq_##S, V, V, 0x4E219800L | size) \
  __FTLN_UN(vrndpq_##S, V, V, 0x4EA18800L | size) \
  __FTLN_UN(vrndaq_##S, V, V, 0x6E218800L | size) \
  __FTLN_ACC(vfmaq_##S, V, V, 0x4E20CC00L | size) \
  __FTLN_ACC(vfmsq_##S, V, V, 0x4EA0CC00L | size) \
  inline V vmulq_n_##S(V a, T b) { return vmulq_##S(a, vdupq_n_##S(b)); } \
  inline V vfmaq_n_##S(V a, V b, T c) { return vfmaq_##S(a, b, vdupq_n_##S(c)); } \
  inline V vfmsq_n_##S(V a, V b, T c) { return vfmsq_##S(a, b, vdupq_n_##S(c)); } \
  inline V vmlaq_##S(V a, V b, V c) { return vaddq_##S(a, vmulq_##S(b, c)); } \
  inline V vmlsq_##S(V a, V b, V c) { return vsubq_##S(a, vmulq_##S(b, c)); }
__FTLN_FLOAT(f32, float32x4_t, uint32x4_t, float, 0)
__FTLN_FLOAT(f64, float64x2_t, uint64x2_t, double, 1L << 22)
#undef __FTLN_FLOAT
#undef __FTLN_PERMUTE
#undef __FTLN_CMP
#undef __FTLN_ACC

#define __FTLN_CONVERT(N, F, I, U, size) \
  __FTLN_UN(vcvtq_s##N##_f##N, I, F, 0x4EA1B800L | size) \
  __FTLN_UN(vcvtq_u##N##_f##N, U, F, 0x6EA1B800L | size) \
  __FTLN_UN(vcvtq_f##N##_s##N, F, I, 0x4E21D800L | size) \
  __FTLN_UN(vcvtq_f##N##_u##N, F, U, 0x6E21D800L | size)
__FTLN_CONVERT(32, float32x4_t, int32x4_t, uint32x4_t, 0)
__FTLN_CONVERT(64, float64x2_t, int64x2_t, uint64x2_t, 1L << 22)
#undef __FTLN_CONVERT
__FTLN_UN(vrev64q_f32, float32x4_t, float32x4_t, 0x4EA00800L)
__FTLN_BIN(vpaddq_f32, float32x4_t, float32x4_t, 0x6E20D400L)
__FTLN_BIN(vpaddq_f64, float64x2_t, float64x2_t, 0x6E60D400L)

// The instruction bits do not always tell us whether the input or output
// occupies D or Q. Keep that width explicit for exact 8-byte accesses.
#define __FTLN_IN64 (1L << 32)
#define __FTLN_OUT64 (1L << 33)
#define __FTLN_HALF(S, Q, D, T, N) \
  typedef struct D { _Alignas(8) T __ftl_v[N]; } D; \
  typedef D __ftln_d_##S; \
  inline D vld1_##S(const T* p) { D d; __builtin_ftl_vmovd(&d, p); return d; } \
  inline void vst1_##S(T* p, D d) { __builtin_ftl_vmovd(p, &d); } \
  __FTLN_UN(vget_low_##S, D, Q, 0x5E080400L | __FTLN_OUT64) \
  __FTLN_UN(vget_high_##S, D, Q, 0x5E180400L | __FTLN_OUT64) \
  __FTLN_BIN(vcombine_##S, Q, D, 0x4EC03800L | __FTLN_IN64)
__FTLN_HALF(u8, uint8x16_t, uint8x8_t, uint8_t, 8)
__FTLN_HALF(s8, int8x16_t, int8x8_t, int8_t, 8)
__FTLN_HALF(u16, uint16x8_t, uint16x4_t, uint16_t, 4)
__FTLN_HALF(s16, int16x8_t, int16x4_t, int16_t, 4)
__FTLN_HALF(u32, uint32x4_t, uint32x2_t, uint32_t, 2)
__FTLN_HALF(s32, int32x4_t, int32x2_t, int32_t, 2)
__FTLN_HALF(u64, uint64x2_t, uint64x1_t, uint64_t, 1)
__FTLN_HALF(s64, int64x2_t, int64x1_t, int64_t, 1)
__FTLN_HALF(f32, float32x4_t, float32x2_t, float, 2)
__FTLN_HALF(f64, float64x2_t, float64x1_t, double, 1)
#undef __FTLN_HALF

#define __FTLN_WIDTH(S, W, D, Q, bits, size, uns) \
  __FTLN_UN(vmovl_##S, Q, D, 0x0F00A400L | (bits << 16) | uns | __FTLN_IN64) \
  __FTLN_UN(vmovn_##W, D, Q, 0x0E212800L | size | __FTLN_OUT64) \
  __FTLN_UN(vqmovn_##W, D, Q, 0x0E214800L | size | uns | __FTLN_OUT64)
__FTLN_WIDTH(u8, u16, uint8x8_t, uint16x8_t, 8, 0, 1L << 29)
__FTLN_WIDTH(s8, s16, int8x8_t, int16x8_t, 8, 0, 0)
__FTLN_WIDTH(u16, u32, uint16x4_t, uint32x4_t, 16, 1L << 22, 1L << 29)
__FTLN_WIDTH(s16, s32, int16x4_t, int32x4_t, 16, 1L << 22, 0)
__FTLN_WIDTH(u32, u64, uint32x2_t, uint64x2_t, 32, 2L << 22, 1L << 29)
__FTLN_WIDTH(s32, s64, int32x2_t, int64x2_t, 32, 2L << 22, 0)
__FTLN_UN(vqmovun_s16, uint8x8_t, int16x8_t, 0x2E212800L | __FTLN_OUT64)
__FTLN_UN(vqmovun_s32, uint16x4_t, int32x4_t, 0x2E612800L | __FTLN_OUT64)
__FTLN_UN(vqmovun_s64, uint32x2_t, int64x2_t, 0x2EA12800L | __FTLN_OUT64)
#undef __FTLN_WIDTH
#undef __FTLN_OUT64
#undef __FTLN_IN64
#undef __FTLN_UN
#undef __FTLN_BIN

// Four singles need two pairwise adds. For doubles a single pairwise
// operation is already a full reduction.
inline float vaddvq_f32(float32x4_t a) {
    float32x4_t p = vpaddq_f32(a, a);
    return __builtin_ftl_vnredf(0x7E30D800L, &p);
}
inline double vaddvq_f64(float64x2_t a) { return __builtin_ftl_vnredd(0x7E70D800L, &a); }
#define __FTLN_REDUCE(S, V, T, red, base) \
  inline T vminvq_##S(V a) { return red(base | 0x80F800L, &a); } \
  inline T vmaxvq_##S(V a) { return red(base | 0x00F800L, &a); } \
  inline T vminnmvq_##S(V a) { return red(base | 0x80C800L, &a); } \
  inline T vmaxnmvq_##S(V a) { return red(base | 0x00C800L, &a); }
__FTLN_REDUCE(f32, float32x4_t, float, __builtin_ftl_vnredf, 0x6E300000L)
__FTLN_REDUCE(f64, float64x2_t, double, __builtin_ftl_vnredd, 0x7E700000L)
#undef __FTLN_REDUCE

// The D aliases let both widths share the same source/destination table.
// Keep the moves width-specific so a D cast reads exactly eight bytes.
#define __FTLN_CAST(S, V, D, R) \
  inline R vreinterpretq_##D##_##S(V a) { R r; __builtin_ftl_vmov(&r, &a); return r; } \
  inline __ftln_d_##D vreinterpret_##D##_##S(__ftln_d_##S a) { __ftln_d_##D r; __builtin_ftl_vmovd(&r, &a); return r; }
#define __FTLN_CASTS(S, V) \
  __FTLN_CAST(S, V, u8, uint8x16_t) __FTLN_CAST(S, V, s8, int8x16_t) \
  __FTLN_CAST(S, V, u16, uint16x8_t) __FTLN_CAST(S, V, s16, int16x8_t) \
  __FTLN_CAST(S, V, u32, uint32x4_t) __FTLN_CAST(S, V, s32, int32x4_t) \
  __FTLN_CAST(S, V, u64, uint64x2_t) __FTLN_CAST(S, V, s64, int64x2_t) \
  __FTLN_CAST(S, V, f32, float32x4_t) __FTLN_CAST(S, V, f64, float64x2_t)
__FTLN_CASTS(u8, uint8x16_t)
__FTLN_CASTS(s8, int8x16_t)
__FTLN_CASTS(u16, uint16x8_t)
__FTLN_CASTS(s16, int16x8_t)
__FTLN_CASTS(u32, uint32x4_t)
__FTLN_CASTS(s32, int32x4_t)
__FTLN_CASTS(u64, uint64x2_t)
__FTLN_CASTS(s64, int64x2_t)
__FTLN_CASTS(f32, float32x4_t)
__FTLN_CASTS(f64, float64x2_t)
#undef __FTLN_CASTS
#undef __FTLN_CAST

// The driver injects this marked macro block into user code. The lane or
// shift count is part of the opcode, so check it before encoding and keep
// each non-constant operand in a distinct temporary for single evaluation.
// The enum folds the entire encoding before IR generation, even at -O0.
//@intrinsics arm_neon.h
#define __FTLN_IMM(n, lo, hi, enc) \
    _Static_assert((n) >= (lo) && (n) <= (hi), "invalid NEON immediate"); enum { __ftln_op = (enc) }
#define __FTLN_SHIFT(V, a, n, bits, op, rev) ({ \
    __FTLN_IMM(n, rev, bits - 1 + rev, op | ((rev ? bits * 2L - (n) : bits + (long)(n)) << 16)); \
    V __ftln_a = (a), __ftln_r; __builtin_ftl_vnop1(__ftln_op, &__ftln_r, &__ftln_a); __ftln_r; })
#define __FTLN_SHL(V, a, n, bits) __FTLN_SHIFT(V, a, n, bits, 0x4F005400L, 0)
#define __FTLN_USHR(V, a, n, bits) __FTLN_SHIFT(V, a, n, bits, 0x6F000400L, 1)
#define __FTLN_SSHR(V, a, n, bits) __FTLN_SHIFT(V, a, n, bits, 0x4F000400L, 1)
#define vshlq_n_u8(a, n)  __FTLN_SHL(uint8x16_t, a, n, 8)
#define vshlq_n_s8(a, n)  __FTLN_SHL(int8x16_t, a, n, 8)
#define vshlq_n_u16(a, n) __FTLN_SHL(uint16x8_t, a, n, 16)
#define vshlq_n_s16(a, n) __FTLN_SHL(int16x8_t, a, n, 16)
#define vshlq_n_u32(a, n) __FTLN_SHL(uint32x4_t, a, n, 32)
#define vshlq_n_s32(a, n) __FTLN_SHL(int32x4_t, a, n, 32)
#define vshlq_n_u64(a, n) __FTLN_SHL(uint64x2_t, a, n, 64)
#define vshlq_n_s64(a, n) __FTLN_SHL(int64x2_t, a, n, 64)
#define vshrq_n_u8(a, n)  __FTLN_USHR(uint8x16_t, a, n, 8)
#define vshrq_n_s8(a, n)  __FTLN_SSHR(int8x16_t, a, n, 8)
#define vshrq_n_u16(a, n) __FTLN_USHR(uint16x8_t, a, n, 16)
#define vshrq_n_s16(a, n) __FTLN_SSHR(int16x8_t, a, n, 16)
#define vshrq_n_u32(a, n) __FTLN_USHR(uint32x4_t, a, n, 32)
#define vshrq_n_s32(a, n) __FTLN_SSHR(int32x4_t, a, n, 32)
#define vshrq_n_u64(a, n) __FTLN_USHR(uint64x2_t, a, n, 64)
#define vshrq_n_s64(a, n) __FTLN_SSHR(int64x2_t, a, n, 64)

#define __FTLN_EXT(V, a, b, n, bytes) ({ \
    __FTLN_IMM(n, 0, 16 / bytes - 1, 0x6E000000L | ((n) * bytes << 11)); \
    V __ftln_a = (a), __ftln_b = (b), __ftln_r; \
    __builtin_ftl_vnop2(__ftln_op, &__ftln_r, &__ftln_a, &__ftln_b); __ftln_r; })
#define vextq_u8(a, b, n)  __FTLN_EXT(uint8x16_t, a, b, n, 1)
#define vextq_s8(a, b, n)  __FTLN_EXT(int8x16_t, a, b, n, 1)
#define vextq_u16(a, b, n) __FTLN_EXT(uint16x8_t, a, b, n, 2)
#define vextq_s16(a, b, n) __FTLN_EXT(int16x8_t, a, b, n, 2)
#define vextq_u32(a, b, n) __FTLN_EXT(uint32x4_t, a, b, n, 4)
#define vextq_s32(a, b, n) __FTLN_EXT(int32x4_t, a, b, n, 4)
#define vextq_u64(a, b, n) __FTLN_EXT(uint64x2_t, a, b, n, 8)
#define vextq_s64(a, b, n) __FTLN_EXT(int64x2_t, a, b, n, 8)
#define vextq_f32(a, b, n) __FTLN_EXT(float32x4_t, a, b, n, 4)
#define vextq_f64(a, b, n) __FTLN_EXT(float64x2_t, a, b, n, 8)

#define __FTLN_LANE(n, bytes) (((2 * (n) + 1) * bytes) << 16)
#define __FTLN_DUP(V, a, n, bytes) ({ \
    __FTLN_IMM(n, 0, 16 / bytes - 1, 0x4E000400L | __FTLN_LANE(n, bytes)); \
    V __ftln_a = (a), __ftln_r; __builtin_ftl_vnop1(__ftln_op, &__ftln_r, &__ftln_a); __ftln_r; })
#define __FTLN_INS(V, a, b, n, bytes) ({ \
    __FTLN_IMM(n, 0, 16 / bytes - 1, 0x6E000400L | __FTLN_LANE(n, bytes)); \
    V __ftln_a = (a), __ftln_b = (b), __ftln_r; \
    __builtin_ftl_vnop2(__ftln_op, &__ftln_r, &__ftln_a, &__ftln_b); __ftln_r; })
#define __FTLN_GET(V, a, n, bytes, red) ({ \
    __FTLN_IMM(n, 0, 16 / bytes - 1, 0x5E000400L | __FTLN_LANE(n, bytes)); \
    V __ftln_a = (a); red(__ftln_op, &__ftln_a); })
#define vdupq_laneq_f32(a, n) __FTLN_DUP(float32x4_t, a, n, 4)
#define vdupq_laneq_f64(a, n) __FTLN_DUP(float64x2_t, a, n, 8)
#define vsetq_lane_f32(x, a, n) __FTLN_INS(float32x4_t, a, vdupq_n_f32(x), n, 4)
#define vsetq_lane_f64(x, a, n) __FTLN_INS(float64x2_t, a, vdupq_n_f64(x), n, 8)
#define vgetq_lane_f32(a, n) __FTLN_GET(float32x4_t, a, n, 4, __builtin_ftl_vnredf)
#define vgetq_lane_f64(a, n) __FTLN_GET(float64x2_t, a, n, 8, __builtin_ftl_vnredd)

// Keep the signedness and access width of the declared lane. In
// particular, the Q-register reduction builtins would overread a D value.
#define __FTLN_READ(V, a, n) ({ \
    V __ftln_a = (a); \
    __FTLN_IMM(n, 0, sizeof(V) / sizeof(__ftln_a.__ftl_v[0]) - 1, (n)); \
    __ftln_a.__ftl_v[__ftln_op]; })
#define vgetq_lane_u8(a, n)  __FTLN_READ(uint8x16_t, a, n)
#define vgetq_lane_s8(a, n)  __FTLN_READ(int8x16_t, a, n)
#define vgetq_lane_u16(a, n) __FTLN_READ(uint16x8_t, a, n)
#define vgetq_lane_s16(a, n) __FTLN_READ(int16x8_t, a, n)
#define vgetq_lane_u32(a, n) __FTLN_READ(uint32x4_t, a, n)
#define vgetq_lane_s32(a, n) __FTLN_READ(int32x4_t, a, n)
#define vgetq_lane_u64(a, n) __FTLN_READ(uint64x2_t, a, n)
#define vgetq_lane_s64(a, n) __FTLN_READ(int64x2_t, a, n)
#define vget_lane_u8(a, n)  __FTLN_READ(uint8x8_t, a, n)
#define vget_lane_s8(a, n)  __FTLN_READ(int8x8_t, a, n)
#define vget_lane_u16(a, n) __FTLN_READ(uint16x4_t, a, n)
#define vget_lane_s16(a, n) __FTLN_READ(int16x4_t, a, n)
#define vget_lane_u32(a, n) __FTLN_READ(uint32x2_t, a, n)
#define vget_lane_s32(a, n) __FTLN_READ(int32x2_t, a, n)
#define vget_lane_u64(a, n) __FTLN_READ(uint64x1_t, a, n)
#define vget_lane_s64(a, n) __FTLN_READ(int64x1_t, a, n)
#define vget_lane_f32(a, n) __FTLN_READ(float32x2_t, a, n)
#define vget_lane_f64(a, n) __FTLN_READ(float64x1_t, a, n)

#define vst1_lane_s16(p, a, n) ({ int16_t* __ftln_p = (p); (void)(*__ftln_p = vget_lane_s16(a, n)); })

// FMLA by element splits the .4S lane index over bits 21 and 11.
// For .2D only bit 11 is used.
#define __FTLN_FMA(V, a, b, c, n, lanes, op) ({ \
    __FTLN_IMM(n, 0, lanes - 1, op); \
    V __ftln_a = (a), __ftln_b = (b), __ftln_c = (c), __ftln_r; \
    __builtin_ftl_vnop3(__ftln_op, &__ftln_r, &__ftln_a, &__ftln_b, &__ftln_c); __ftln_r; })
#define __FTLN_F32_INDEX(n) ((((n) & 1) << 21) | (((n) >> 1) << 11))
#define vfmaq_laneq_f32(a, b, c, n) __FTLN_FMA(float32x4_t, a, b, c, n, 4, 0x4F801000L | __FTLN_F32_INDEX(n))
#define vfmaq_laneq_f64(a, b, c, n) __FTLN_FMA(float64x2_t, a, b, c, n, 2, 0x4FC01000L | ((n) << 11))
#define vfmsq_laneq_f32(a, b, c, n) __FTLN_FMA(float32x4_t, a, b, c, n, 4, 0x4F805000L | __FTLN_F32_INDEX(n))
#define vfmsq_laneq_f64(a, b, c, n) __FTLN_FMA(float64x2_t, a, b, c, n, 2, 0x4FC05000L | ((n) << 11))
//@end-intrinsics
#endif
