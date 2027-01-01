#include <ftl/json.h>

struct Entry {
    std::string name;
    double price;
    int count = 3;
};

bool roundtrip(const std::string&);

int main() {
    auto item = ftl::json::read<Entry>(R"({"name":"book","price":3.125})");
    if (!item || item->count != 3 || item->price != 3.125) return 1;
    if (ftl::json::read<Entry>(R"({"name":"book"})")) return 2;
    auto text = ftl::json::write(*item);
    if (text != R"({"name":"book","price":3.125,"count":3})") return 3;
    return !roundtrip(text);
}
