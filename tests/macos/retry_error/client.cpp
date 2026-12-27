#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <pthread.h>
#include <system_error>
#include <unistd.h>
extern "C" int retry();
static_assert(int(std::errc::resource_unavailable_try_again) == EAGAIN);
static_assert(int(std::errc::resource_deadlock_would_occur) == EDEADLK);
int main() {
    int p[2];
    char c;
    if (pipe(p) || fcntl(p[0], F_SETFL, O_NONBLOCK)) return 1;
    if (read(p[0], &c, 1) != -1 || errno != EWOULDBLOCK) return 2;
    if (retry() != -EAGAIN || EAGAIN != EWOULDBLOCK) return 3;
    if (pthread_join(pthread_self(), nullptr) != EDEADLK) return 4;
    if (strcmp(strerrorname_np(EDEADLK), "EDEADLK")) return 5;
    return !strstr(strerror(EAGAIN), "temporarily unavailable");
}
