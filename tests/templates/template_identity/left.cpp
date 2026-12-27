#include "apply.h"
namespace { struct Hidden { int operator()() const { return 1; } }; }
static int target() { return 1; }
template<class T> static __attribute__((noinline)) int local(T) { return 1; }
bool left() {
    struct Local { int operator()() const { return apply([] { return 1; }); } };
    enum class Flag { value };
    int a[] = {2, 1};
    std::sort(a, a + 2, [](int x, int y) { return x < y; });
    return count<Flag>() == 1 && a[0] == 1 && apply([] { return 1; }) == 1
        && apply(Local{}) == 1 && apply(Hidden{}) == 1 && local(0) == 1
        && call<target>() == 1 && call<&target>() == 1 && Caller::run<target>() == 1;
}
int left_count() { return shared(); }
