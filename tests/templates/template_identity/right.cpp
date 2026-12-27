#include "apply.h"
namespace { struct Hidden { int operator()() const { return 2; } }; }
static int target() { return 2; }
template<class T> static __attribute__((noinline)) int local(T) { return 2; }
bool right() {
    struct Local { int operator()() const { return apply([] { return 2; }); } };
    enum class Flag { value };
    int a[] = {2, 1};
    std::sort(a, a + 2, [](int x, int y) { return x > y; });
    return count<Flag>() == 1 && a[0] == 2 && apply([] { return 2; }) == 2
        && apply(Local{}) == 2 && apply(Hidden{}) == 2 && local(0) == 2
        && call<target>() == 2 && call<&target>() == 2 && Caller::run<target>() == 2;
}
int right_count() { return shared(); }
