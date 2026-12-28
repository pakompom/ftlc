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

// Large overload sets filter on the first two arguments before ranking.
// Losing the library base here would silently select the ellipsis.
int lookup(int, std::string&) { return 9; }
int lookup(int, std::vector<int>&) { return 10; }
int lookup(...) { return 0; }
#define OTHER(N) int lookup(int, int (&)[N])
OTHER(1); OTHER(2); OTHER(3); OTHER(4); OTHER(5);
OTHER(6); OTHER(7); OTHER(8); OTHER(9); OTHER(10);
OTHER(11); OTHER(12); OTHER(13);

int main() {
    Reader in;
    Key k;
    Values v;
    return pick(k) != 2 || ptr(&k) != 3 || (in >> k) != 6 || pick(v) != 7
        || lookup(0, k) != 9 || lookup(0, v) != 10;
}
