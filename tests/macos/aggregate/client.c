#include "calls.h"
static Triple mix(Triple t) {
    Triple r={t.a+t.b, t.a-t.b, t.c+t.a*t.b};
    return r;
}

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
    Aligned pair={300,400};
    if (reader()(1,2,3,4,5,6,7,8,&v,pair,tri,v,p,40)!=752 || v.b!=80) return 9;
    if (invoke(unpack)!=372) return 10;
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
    // Named HFAs use their lane alignment on the stack.
    if (spill_area(1,2,3,4,5,6,7,8,9,box,10)!=49) return 13;
    // The first two signed fields share a register, the last occupies half of one.
    Triple input={-5,3,-7};
    Triple result=apply(mix,input);
    if (result.a!=-2 || result.b!=-8 || result.c!=-22) return 14;
}
