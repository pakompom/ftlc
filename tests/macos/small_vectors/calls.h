typedef unsigned char Byte __attribute__((vector_size(1)));
typedef short Coord __attribute__((vector_size(2)));
typedef unsigned Word __attribute__((vector_size(4)));
typedef signed char Delta __attribute__((vector_size(2)));
typedef short Point __attribute__((vector_size(4)));
typedef unsigned char RGB __attribute__((ext_vector_type(3)));
typedef unsigned char Pixel __attribute__((ext_vector_type(4)));

#ifdef __cplusplus
extern "C" {
#endif
Pixel paint(Pixel (*)(Pixel), RGB, Byte);
RGB channels(Pixel);
Byte alpha(Pixel);
Delta difference(Point, Point);
Point move_point(Point, Delta);
Coord spill(int, int, int, int, int, int, int, int, Byte, Delta, Coord, int);
Word flip(Word);
#ifdef __cplusplus
}
#endif
