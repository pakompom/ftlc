static const char32_t rows[][2] = { U"x", U"y" };
static const char16_t narrow[][4] = { u"\U00010000", u"xy" };
static const wchar_t wide[3][3] = {L"a", L"bc"};
int main() {
    return sizeof(rows) != 4 * sizeof(char32_t)
        || rows[0][0] != U'x' || rows[1][0] != U'y' || rows[1][1]
        || narrow[0][0] != 0xd800 || narrow[0][1] != 0xdc00 || narrow[0][2]
        || narrow[1][1] != u'y' || wide[1][1] != L'c' || wide[2][0];
}
