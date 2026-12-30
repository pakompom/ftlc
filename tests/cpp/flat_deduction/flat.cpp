#include <flat_map>
#include <flat_set>
#include <utility>

int main() {
    std::pair<int, int> items[]{{8, 3}, {4, 7}};
    std::flat_map map(items, items + 2);
    int keys[]{3, 5, 3};
    std::flat_set set(std::from_range, keys);
    std::flat_multimap many{std::pair{9, 2}, std::pair{9, 4}};
    std::flat_multiset repeated{1, 1, 2};
    return map.at(4) != 7 || set.size() != 2 || !set.contains(5) || many.count(9) != 2 || repeated.count(1) != 2;
}
