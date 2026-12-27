#pragma once
struct Answer { long value, total, ok; };
typedef struct Answer (*callback)(int, int, double, double);
