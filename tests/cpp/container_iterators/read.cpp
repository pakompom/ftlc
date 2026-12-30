#include <string>
#include <vector>

int read(std::vector<int>::iterator i, std::string::const_iterator s) {
    return s[1] == 'x' ? 10 * *i + i[1] : -1;
}
