// The qualifier must select List's subobject past Guard, and bypass
// Values::insert. Check both qualified and unqualified iterator names.
#include <string>
#include <vector>
struct Guard { int sentinel = 41; };
struct List : std::vector<int> {};
struct Values : Guard, List {
    iterator insert(iterator pos, int x);
};
List::iterator Values::insert(iterator pos, int x) { return List::insert(pos, x); }
int read(List::iterator pos) { return *pos; }
struct Text : std::string {};
struct Message : Text {
    void push_back(char v) { Text::push_back(v); }
};
int read(Text::const_iterator pos) { return *pos; }
int main() {
    Values vs;
    vs.push_back(1);
    auto i = vs.insert(vs.begin(), 7);
    Message s;
    s.push_back('Q');
    return vs.size() != 2 || read(i) != 7 || vs[1] != 1 || vs.sentinel != 41 || read(s.begin()) != 'Q';
}
