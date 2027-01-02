#include <algorithm>
#include <list>
#include <math.h>
#include <stdlib.h>
#include <string>
#include <string.h>
#include <thread>

namespace {
enum Node { other, pv };
template <Node n> int search(int a) { return n == pv ? a : -a; }
template <class T> struct list { T value = 4; };
struct thread { int value = 3; };
struct string { int value = 8; };
int to_string(double) { return 5; }
int count = 6;
int abs(int) { return 99; }
size_t strlen(const char*) { return 99; }
}

namespace app {
template <class T> T* max_element(T* first, T*) { return first; }
template <class T> T* min_element(T*, T* last) { return last; }
}
using namespace app;
using std::min_element;

struct Worker {
    int search() { return ::search<pv>(7); }
};

bool after_import();
bool direct_import();

int main() {
    if (Worker().search() != 7 || ::thread().value != 3 || ::list<int>().value != 4) return 1;
    if (::to_string(1) != 5 || ::count != 6 || ::string().value != 8) return 2;
    int a[] = {1, 2, 3}, b[] = {2, 3};
    if (::max_element(a, a + 3) != a || std::max_element(a, a + 3) != a + 2) return 3;
    // Direct declarations win over implicit and explicit using-directives.
    if (::strlen("abc") != 3 || ::abs(-2) != 2 || ::min_element(a, a + 3) != a) return 4;
    if (std::search(a, a + 3, b, b + 2) != a + 1 || std::count(a, a + 3, 2) != 1) return 5;
    return !direct_import() || !after_import() || std::list<int>{1, 2}.size() != 2 || std::thread().joinable();
}

using namespace std;
bool after_import() { return ::to_string(1) == "1"; }
