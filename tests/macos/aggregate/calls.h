#include <stdarg.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int num, den; } Ratio;
typedef struct { int a, b, c; } Triple;
typedef struct { unsigned char v[13]; } Odd;
typedef struct { long a, b, c; } Large;
typedef struct { float x, y; } Point;
typedef struct __attribute__((aligned(16))) { Point low, high; } Area;
typedef struct { double v[3]; } Position;
typedef struct { int k; float factor; double value; } Mixed;
typedef struct __attribute__((aligned(16))) { long lo, hi; } Aligned;
typedef Area (*Transform)(int,Area);
typedef Large (*Builder)(int,Large);
typedef long (*Sum)(long,long,long,long,long,long,long,long,Large*,...);
long rescale(long, Ratio, Ratio);
Triple apply(Triple (*)(Triple), Triple);
Area run(Transform, Area);
Area bounds(int) __attribute__((pure));
Odd change(Odd, int);
Position move(Position);
Mixed adjust(Mixed, float);
Large build(int, Large);
Builder builder(void);
long spill_i(int,int,int,int,int,int,int,Triple,int);
float spill_f(float,float,float,float,float,float,float,Point,float);
float spill_area(float,float,float,float,float,float,float,float,float,Area,float);
Sum reader(void);
long invoke(Sum);
static long unpack(long a,long b,long c,long d,long e,long f,long g,long h,Large *source, ...) {
    va_list ap;
    va_start(ap,source);
    source->b=80; // The indirect argument must already be a copy.
    // The ninth named parameter occupies one stack word, so the first
    // unnamed argument needs a full word of padding before it.
    Aligned pair=va_arg(ap,Aligned);
    Triple t=va_arg(ap,Triple);
    Large l=va_arg(ap,Large);
    Position p=va_arg(ap,Position);
    int last=va_arg(ap,int);
    va_end(ap);
    return pair.lo + pair.hi + t.c + l.b + (long)p.v[2] + last;
}
#ifdef __cplusplus
}
#endif
