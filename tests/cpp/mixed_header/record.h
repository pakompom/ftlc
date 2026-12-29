#pragma once
#include "load.h"
struct Record {
    int value;
    Record(int n) : value(load({n})) {}
    ~Record() {}
};
const Record record = NUMBER;
