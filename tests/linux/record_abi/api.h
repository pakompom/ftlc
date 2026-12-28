typedef struct { double x; int y; } Mixed;
typedef struct { long a, b; } Pair;
typedef struct { unsigned char v[3]; } Tiny;
typedef struct { long a, b, c; } Large;
typedef struct { double x, y; } Point;
typedef struct { float x, y, z; } Vec3;
typedef struct { _Alignas(16) long a; long b; } Aligned;
typedef Large (*Callback)(Large, Point, Mixed);

Mixed host_mix(Mixed, Tiny);
Point host_point(Point, Mixed);
Large host_call(Callback, Large, Point, Mixed);
long host_spill(long, long, long, long, long, Pair, long, Tiny);
Large callback(Large, Point, Mixed);
int host_align(long, Aligned, long, double, double, double, double, double, double, Vec3, float);
