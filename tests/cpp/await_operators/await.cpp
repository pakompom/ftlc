#include <coroutine>
struct Task {
    struct promise_type {
        Task get_return_object() { return {}; }
        std::suspend_never initial_suspend() noexcept { return {}; }
        std::suspend_never final_suspend() noexcept { return {}; }
        void unhandled_exception() {}
        void return_void() {}
    };
};
int count;
struct First { std::suspend_never operator co_await() const { ++count; return {}; } };
struct Second {};
std::suspend_never operator co_await(Second) { count += 2; return {}; }
__attribute__((constructor)) static void start() { count = 10; }
Task run() { co_await First{}; co_await Second{}; }
int main() { run(); return count != 13; }
