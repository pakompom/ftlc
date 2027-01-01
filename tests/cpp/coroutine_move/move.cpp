#include <coroutine>
#include <memory>
#include <utility>
#include <vector>

using Values = std::vector<std::unique_ptr<int>>;
struct Task {
    struct promise_type {
        Values values;
        Task get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
        std::suspend_never initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        void return_value(Values v) { values = std::move(v); }
        void unhandled_exception() {}
    };
    std::coroutine_handle<promise_type> h;
    ~Task() { h.destroy(); }
    bool await_ready() const { return true; }
    void await_suspend(std::coroutine_handle<>) {}
    Values await_resume() { return std::move(h.promise().values); }
};

Task one() {
    Values v;
    v.push_back(std::make_unique<int>(21));
    co_return v;
}

Task two() {
    Values v = co_await one();
    v.push_back(std::make_unique<int>(*v[0] * 2));
    co_return v;
}

int main() {
    auto v = two().await_resume();
    return v.size() != 2 || *v[0] != 21 || *v[1] != 42;
}
