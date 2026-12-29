#pragma once
// The hidden C++ tag must leave scope before the C group reads this header.
enum Kind { Number };
typedef struct Number { int value; } NumberData;

#ifdef __cplusplus
namespace config { constexpr int limit = 7; }
using config::limit;
extern "C"
#endif
int load(NumberData);
