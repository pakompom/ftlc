struct Factory {
    template<class T> static T size() { return T(sizeof(T)); }
    template<class T> static T make() { return T(7); }
    template<class T> requires (sizeof(T) == 1) static T* make() { return nullptr; }
    template<class T> static T make(int n) { return T(n); }
};
template<class T> T call(T (*fn)()) { return fn(); }
template<class T> T call_one(T (*fn)(int)) { return fn(23); }
int main() {
    return call(Factory::size<int>) != sizeof(int)
        || call(Factory::size<long>) != sizeof(long)
        || call(Factory::make<long>) != 7
        || call_one(Factory::make<int>) != 23
        || call_one(Factory::make<long>) != 23;
}
