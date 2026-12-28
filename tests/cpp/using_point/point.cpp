struct Item {
    operator int() const { return 7; }
};
namespace baseline {
    int rank(int i) { return i; }
}
namespace exact {
    int rank(Item) { return 9; }
}
namespace imports { using namespace baseline; }
using namespace imports;
template<class T> int before(T x) { return rank(x); }
namespace imports { using namespace exact; }
template<class T> int after(T x) { return rank(x); }

int main() {
    return before(Item{}) != 7 || after(Item{}) != 9;
}
