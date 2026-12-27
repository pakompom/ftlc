// The nearer parameter can itself have an indirect library base.
// Exercise references, pointers and a member competing with a free operator.
#include <string>
#include <vector>
struct Name : std::string {};
struct Path : Name {};
struct Key : Path {};
int pick(const std::string&) { return 1; }
int pick(const Path&) { return 2; }
int ptr(const Path*) { return 3; }
int ptr(const std::string*) { return 4; }
struct Reader { int operator>>(std::string&) { return 5; } };
int operator>>(Reader&, Name&) { return 6; }
struct List : std::vector<int> {};
struct Values : List {};
int pick(List&) { return 7; }
int pick(std::vector<int>&) { return 8; }
int main() {
    Reader in;
    Key k;
    Values v;
    return pick(k) != 2 || ptr(&k) != 3 || (in >> k) != 6 || pick(v) != 7;
}
