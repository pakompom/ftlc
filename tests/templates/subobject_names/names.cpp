#include <string_view>

struct Row { int first, second; };
template<class T> struct Ptr { const T* value; };
struct Pair { const int* left; const int* right; };
inline constexpr Row row{1, 2};

// Reflection code can take member addresses without constructing the row.
union Box { char pad; Row row; };
inline constexpr Box box{'?'};

template<auto P> consteval std::string_view name() { return __PRETTY_FUNCTION__; }

int main() {
    static_assert(name<&row.first>().find("(& row.Row::first)") != std::string_view::npos);
    static_assert(name<Ptr<Row>{&row}>().find("Ptr<Row>{(& row)}") != std::string_view::npos);
    constexpr auto both = name<Pair{&box.row.first, &box.row.second}>();
    static_assert(both.find("Pair{(& box.Box::row.Row::first), (& box.Box::row.Row::second)}") != std::string_view::npos);
    constexpr auto first = name<Ptr<int>{&box.row.first}>();
    constexpr auto second = name<Ptr<int>{&box.row.second}>();
    return first.find("Ptr<int>{(& box.Box::row.Row::first)}") == std::string_view::npos ||
           second.find("Ptr<int>{(& box.Box::row.Row::second)}") == std::string_view::npos;
}
