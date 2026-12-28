namespace app {
template<class T> struct Handle {
    T value;
    ~Handle();
};
}

int released;
template<class T> inline app::Handle<T>::~Handle<T>() { released += value; }

int main() {
    {
        app::Handle<int> a{40};
        app::Handle<short> b{2};
    }
    return released != 42;
}
