#include <exception>

int seen;

void cleanup() noexcept {
    try {
        if (std::uncaught_exceptions() == 1) ++seen;
        throw 1;
    } catch (int) {
        if (std::uncaught_exceptions() == 1) ++seen;
    }
}
