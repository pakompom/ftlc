#pragma once
template<class T> struct Item {
    int probe() { return T::unavailable; }
    int value() { return 13; }
};
using Method = decltype(&Item<int>::probe);
int invoke(Method);
