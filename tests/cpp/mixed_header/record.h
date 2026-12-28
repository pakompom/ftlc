#pragma once
extern "C" int load(int);
struct Record {
    int value;
    Record(int n) : value(load(n)) {}
    ~Record() {}
};
const Record record = NUMBER;
