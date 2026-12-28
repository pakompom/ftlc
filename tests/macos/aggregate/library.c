#include "calls.h"
long rescale(long x, Ratio a, Ratio b) { return x*a.num*b.den/(a.den*b.num); }
Triple apply(Triple (*f)(Triple), Triple argument) { return f(argument); }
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
float spill_area(float a,float b,float c,float d,float e,float f,float g,float h,float i,Area v,float j) {
    return i+v.low.x+v.high.y+j;
}
Sum reader(void) { return unpack; }
long invoke(Sum f) {
    Aligned pair={100,200};
    Triple t={1,2,3};
    Large l={11,12,13};
    Position p={{21,22,23}};
    return f(1,2,3,4,5,6,7,8,&l,pair,t,l,p,34);
}
