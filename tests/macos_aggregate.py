"""Use Clang as the other side of a Darwin ABI call. Pass the path to FTLC."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


header = r"""
#include <stdarg.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int num, den; } Ratio;
typedef struct { int a, b, c; } Triple;
typedef struct { unsigned char v[13]; } Odd;
typedef struct { long a, b, c; } Large;
typedef struct { float x, y; } Point;
typedef struct { Point low, high; } Area;
typedef struct { double v[3]; } Position;
typedef struct { int k; float factor; double value; } Mixed;
typedef Area (*Transform)(int,Area);
typedef Large (*Builder)(int,Large);
typedef long (*Sum)(Large*,...);
long rescale(long, Ratio, Ratio);
Area run(Transform, Area);
Area bounds(int) __attribute__((pure));
Odd change(Odd, int);
Position move(Position);
Mixed adjust(Mixed, float);
Large build(int, Large);
Builder builder(void);
long spill_i(int,int,int,int,int,int,int,Triple,int);
float spill_f(float,float,float,float,float,float,float,Point,float);
Sum reader(void);
long invoke(Sum);
static long unpack(Large *source, ...) {
    va_list ap;
    va_start(ap,source);
    source->b=80; // The indirect argument must already be a copy.
    Triple t=va_arg(ap,Triple);
    Large l=va_arg(ap,Large);
    Position p=va_arg(ap,Position);
    int last=va_arg(ap,int);
    va_end(ap);
    return t.c + l.b + (long)p.v[2] + last;
}
#ifdef __cplusplus
}
#endif
"""

library = r"""
#include "abi.h"
long rescale(long x, Ratio a, Ratio b) { return x*a.num*b.den/(a.den*b.num); }
Area run(Transform f, Area value) { return f(17,value); }
Area bounds(int x) { Area a={{x,x+1},{x+2,x+3}}; return a; }
Odd change(Odd s, int k) { s.v[12] += k; return s; }
Position move(Position p) { p.v[0]+=2; p.v[1]-=5; p.v[2]*=2; return p; }
Mixed adjust(Mixed m, float x) { m.k+=2; m.factor-=x; m.value*=x; return m; }
Large build(int k, Large v) { v.a+=k; v.b-=k; v.c*=k; return v; }
Builder builder(void) { return build; }
long spill_i(int a,int b,int c,int d,int e,int f,int g,Triple v,int j) {
    return a+b+c+d+e+f+g+v.a+2*v.b+4*v.c+8*j;
}
float spill_f(float a,float b,float c,float d,float e,float f,float g,Point v,float j) {
    return a+b+c+d+e+f+g+v.x+2*v.y+4*j;
}
Sum reader(void) { return unpack; }
long invoke(Sum f) {
    Triple t={1,2,3};
    Large l={11,12,13};
    Position p={{21,22,23}};
    return f(&l,t,l,p,34);
}
"""

client = r"""
#include "abi.h"
static Area transform(int k, Area a) {
    a.low.x+=k; a.low.y*=k; a.high.x-=k; a.high.y+=1;
    return a;
}
int main(int argc, char **argv) {
    Ratio ms={1,1000}, frame={1,60};
    if (rescale(100,ms,frame)!=6) return 1;
    Odd o={{1,2,3,4,5,6,7,8,9,10,11,12,13}};
    o=change(o,11);
    if (o.v[0]!=1 || o.v[8]!=9 || o.v[12]!=24) return 2;
    Position p={{1,5,3}};
    if (move(p).v[2]!=6) return 3;
    Area box={{1,3},{10,11}};
    box=run(transform,box);
    if (box.low.x!=18 || box.low.y!=51 || box.high.x!=-7 || box.high.y!=12) return 4;
    // Neither two-word argument fits in the one register left.
    Point pt={1,2};
    Triple tri={2,3,10};
    if (spill_i(1,2,3,4,5,6,7,tri,21)!=244) return 5;
    if (spill_f(1,2,3,4,5,6,7,pt,21)!=117) return 6;
    // The indirect call needs both a function address and x8 for its result.
    Large v={5,4,3};
    Large w=build(2,v);
    if (v.a!=5 || w.a!=7 || w.b!=2 || w.c!=6) return 7;
    v=builder()(3,w);
    if (v.a!=10 || v.b!=-1 || v.c!=18) return 8;
    // Both 24-byte values cross the variadic boundary. Large travels by
    // address while Position is a homogeneous floating-point aggregate.
    if (reader()(&v,tri,v,p,40)!=52 || v.b!=80) return 9;
    if (invoke(unpack)!=72) return 10;
    // Hoisting a pure call must not strand its other result registers.
    float total=0;
    for (int i=0; i<argc+3; ++i) {
        Area a=bounds(argc);
        total+=a.low.y+a.high.x;
    }
    if (total!=20) return 11;
    // Mixed uses two integer registers, leaving s0 for the final float.
    Mixed m={1,2.5,3.5};
    m=adjust(m,2);
    if (m.k!=3 || m.factor!=0.5 || m.value!=7) return 12;
}
"""

compiler = Path(sys.argv[1]).resolve()
with TemporaryDirectory(dir=Path.cwd()) as temp:
    work = Path(temp)
    (work / "abi.h").write_text(header)
    (work / "library.c").write_text(library)
    subprocess.run(["clang", "-O2", "-dynamiclib", "library.c", "-o", work / "libabi.dylib"],
                   cwd=work, check=True)
    for source in ("client.c", "client.cpp"):
        (work / source).write_text(client)
        for flag in ("-O0", "-O3"):
            subprocess.run([compiler, "--separate", flag, source, "-L.", "-labi", "-o", "app"],
                           cwd=work, check=True)
            subprocess.run([work / "app"], cwd=work, check=True)
