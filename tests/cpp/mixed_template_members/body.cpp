#include "reader.h"
namespace output { struct Value { int n; }; }
namespace model {
// Both the parameter type and the qualified name in the body must still
// be visible when the explicit instantiation of read() needs convert().
template<class T> int Reader<T>::convert(Input x) {
    output::Value value{x.value};
    return value.n;
}
template int Reader<int>::read();
}
