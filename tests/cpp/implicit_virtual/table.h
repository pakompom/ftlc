#pragma once
struct Record;
struct Base { virtual ~Base() {} };
template<class T> struct Pair { int key; T entry; };
template<class T> struct Row { char bytes[sizeof(T)]; };
template<class T> struct Storage {
    Row<T>* p = nullptr;
    ~Storage() { delete[] p; }
};
struct Table : Base { Storage<Pair<Record>> slots; Table(); };
