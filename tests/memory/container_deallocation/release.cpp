// A pointer to a private node still associates the user's namespace
// through its template arguments. Only the explicit call should use ADL.
#include <algorithm>
#include <cstdlib>
#include <deque>
#include <unordered_map>
#include <vector>
namespace app {
struct Key { int n = 0; ~Key() {} };
int calls;
template<class T> void free(T* p) { ++calls; std::free(static_cast<void*>(p)); }
}
int main() {
    {
        std::unordered_map<app::Key*, int> m;
        m.reserve(64);
        std::deque<app::Key> d;
        d.emplace_back();
        std::vector<app::Key> v;
        v.resize(3);
        v.resize(32);
        std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.n < b.n; });
    }
    free(static_cast<app::Key*>(nullptr));
    return app::calls != 1;
}
