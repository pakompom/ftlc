#include <atomic>

static constexpr auto memory_order_relaxed = std::memory_order_release;
std::memory_order order();
int main() {
    return order() != std::memory_order::relaxed || memory_order_relaxed != std::memory_order::release
        || std::memory_order_relaxed != std::memory_order::relaxed;
}
