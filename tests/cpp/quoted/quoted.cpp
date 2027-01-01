#include <iomanip>
#include <memory_resource>
#include <sstream>
#include <string>

namespace app {
int quoted(const std::string&) { return 7; }
int call(const std::string& s) { return quoted(s); }
}

int main() {
    std::pmr::string text = "old";
    auto q = std::quoted(text, '|', '!');
    std::istringstream in("|a!|b!! c|");
    in >> q;
    if (text != "a|b! c") return 1;
    std::ostringstream out;
    out << q << std::quoted("ok");
    if (out.str() != "|a!|b!! c|\"ok\"") return 2;
    return app::call("ok") != 7;
}
