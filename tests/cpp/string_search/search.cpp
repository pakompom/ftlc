#include <cstring>
#include <string_view>

int main() {
    alignas(64) char bytes[192];
    for (int offset = 1; offset <= 16; ++offset) {
        char* p = bytes + offset;
        std::memset(bytes, 'a', sizeof bytes);
        // Matches just outside the view must be ignored in both directions.
        p[-1] = p[145] = 'x';
        std::string_view s(p, 145);
        if (s.find_first_of("xyz") != s.npos || s.find_last_of("xyz") != s.npos) return 1;
        p[15] = 'x';
        p[143] = 'x';
        p[144] = 'y';
        if (s.find_first_of("xyz", 16) != 143 || s.find_last_of("xyz", 142) != 15) return 2;
        if (s.find("xy") != 143 || s.rfind("xa") != 15) return 3;
        p[144] = 0;
        if (std::strlen(p) != 144 || std::strrchr(p, 'x') != p + 143) return 4;
        if (std::memcmp(p + 16, p + 17, 126) || std::strncmp(p + 16, p + 17, 127) >= 0) return 5;
    }
}
