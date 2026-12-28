#include <functional>

int invoke(const std::function<int(int, int)>& callback) {
    return callback(12, 7);
}
