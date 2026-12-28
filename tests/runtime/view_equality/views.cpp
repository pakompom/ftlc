#include <string_view>

extern "C" __attribute__((noinline)) bool is_empty(const char16_t* p, unsigned long n) {
    return std::u16string_view(p, n) == std::u16string_view{};
}

struct Fold : std::char_traits<char16_t> {
    static int compare(const char16_t* a, const char16_t* b, unsigned long n) {
        for (unsigned long i = 0; i < n; ++i)
            if (int d = (a[i] | 32) - (b[i] | 32)) return d;
        return 0;
    }
};

int main(int argc, char**) {
    using View = std::basic_string_view<char16_t, Fold>;
    return !is_empty(nullptr, 0) || is_empty(u"x", argc != 0)
        || std::u16string_view(u"a\0b", 3) == std::u16string_view(u"a\0c", 3)
        || View(u"Ab") != View(u"ab") || View(u"Ab") == View(u"a");
}
