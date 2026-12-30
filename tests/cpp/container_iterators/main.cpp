#include <string>
#include <type_traits>
#include <utility>
#include <vector>

struct Values : std::vector<int> {
    using std::vector<int>::push_back;
    void push_back(const char* x) { push_back(*x - '0'); }
};

int read(Values::iterator, std::string::const_iterator);

int main() {
    using Rows = std::vector<std::pair<int, int>>;
    Rows rows;
    rows.push_back(Rows::value_type(4, 2));
    if (rows.front().second != 2 || Rows::iterator{} != Rows::iterator()) return 1;
    static_assert(!std::is_pointer_v<Values::iterator>);
    static_assert(!std::is_pointer_v<std::string::const_iterator>);
    Values v;
    v.push_back(4);
    v.push_back("2");
    const char text[] = {'a', 'b'};
    std::string s(std::from_range, text);
    s.insert(1, 2, 'x');
    return *v.rbegin() != 2 || s != "axxb" || read(v.begin(), s.cbegin()) != 42;
}
