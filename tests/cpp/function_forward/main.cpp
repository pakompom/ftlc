#include <functional>

int invoke(const std::function<int(int, int)>& callback);
int combine(int first, int second) { return first * 100 + second; }

int main() {
    return invoke(combine) != 1207;
}
