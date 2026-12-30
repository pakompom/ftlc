#pragma once
template<class T> static constexpr T seed = VALUE;
template<class T> static T next() {
    static T value = VALUE;
    return ++value;
}
using Callback = int (*)();
