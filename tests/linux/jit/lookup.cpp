#include <ftl/jit.h>
#include <map>
#include <cstdio>

int main(int, char** argv) {
    ftl::jit::options options;
    options.compiler = argv[1];
    auto m = ftl::jit::compile(R"(
        #include <map>
        extern "C" int lookup(const std::map<int, int>* values) {
            return values->begin()->second;
        }
    )", options);
    if (!m) return std::puts(m.error().c_str()), 1;
    auto lookup = m->get<int(const std::map<int, int>*)>("lookup");
    if (!lookup) return std::puts(lookup.error().c_str()), 2;
    std::map<int, int> values{{7, 42}};
    return lookup(&values) != 42;
}
