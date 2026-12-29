#pragma once
// The hidden C++ tag must leave scope before the C group reads this header.
enum Kind { Number };
typedef struct Number { int value; } NumberData;

#ifdef __cplusplus
extern "C"
#endif
int load(NumberData);
