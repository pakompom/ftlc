#include <atomic>

static constexpr auto memory_order_relaxed = std::memory_order_relaxed;
std::memory_order order() { return memory_order_relaxed; }
