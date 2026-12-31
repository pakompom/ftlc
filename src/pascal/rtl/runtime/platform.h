#include <sys/time.h>
#include <sys/utsname.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <termios.h>
#if defined(__APPLE__)
#include <sys/sysctl.h>
PS_RTL int ps_fp_sysctl(const char* name, void* old, void* size, void* value, size_t length) {
    return sysctlbyname(name, old, (size_t*)size, value, length);
}
#endif

PS_RTL int ps_fp_gettimeofday(void* tv, void* tz) {
    return gettimeofday((struct timeval*)tv, (struct timezone*)tz);
}

// Follow frame records on the current thread's stack. Linux builds can
// use the standalone runtime, which has no libc backtrace entry point.
PS_RTL __attribute__((noinline)) intptr_t ps_capture_backtrace(intptr_t skip, intptr_t count, void** frames) {
    if (!frames || skip < 0 || count <= 0) return 0;
#if defined(__APPLE__)
    auto top = (uintptr_t)pthread_get_stackaddr_np(pthread_self());
#else
    pthread_attr_t attr;
    if (pthread_getattr_np(pthread_self(), &attr)) return 0;
    void* base;
    size_t size;
    int status = pthread_attr_getstack(&attr, &base, &size);
    pthread_attr_destroy(&attr);
    if (status) return 0;
    auto top = (uintptr_t)base + size;
#endif
    intptr_t n = 0;
    auto frame = (uintptr_t)__builtin_frame_address(0);
    while (frame < top && top - frame >= 2*sizeof(void*) && frame % alignof(void*) == 0) {
        auto* record = (uintptr_t*)frame;
        if (!record[1]) break;
        if (skip) --skip;
        else {
            frames[n++] = (void*)record[1];
            if (n == count) break;
        }
        if (record[0] <= frame) break;
        frame = record[0];
    }
    return n;
}

PS_RTL void ps_tty_size(int32_t& width, int32_t& height) {
    winsize size{};
    if (!ioctl(1, TIOCGWINSZ, &size) && size.ws_col && size.ws_row) {
        width = size.ws_col;
        height = size.ws_row;
    }
}

PS_RTL void* ps_tty_input() {
    termios options{};
    if (tcgetattr(0, &options)) return nullptr;
    auto* saved = new termios(options);
    // Read control keys as input, including Ctrl-C and Ctrl-S/Ctrl-Q.
    options.c_lflag &= ~(ICANON | ECHO | ECHONL | ISIG | IEXTEN);
    options.c_iflag &= ~(ICRNL | INLCR | IGNCR | IXON);
    options.c_cc[VMIN] = 1;
    options.c_cc[VTIME] = 0;
    if (!tcsetattr(0, TCSANOW, &options)) return saved;
    delete saved;
    return nullptr;
}
PS_RTL void ps_tty_restore(void* saved) {
    auto* options = (termios*)saved;
    if (!options) return;
    tcsetattr(0, TCSANOW, options);
    delete options;
}
// Distinguish a poll timeout (-1) from end of input (-2).
PS_RTL int ps_tty_read(int timeout) {
    pollfd input{0, POLLIN, 0};
    for (;;) {
        int count = poll(&input, 1, timeout);
        if (!count) return -1;
        if (count > 0) {
            if (!(input.revents & POLLIN)) return -2;
            unsigned char ch;
            auto n = read(0, &ch, 1);
            if (n > 0) return ch;
            if (n == 0) return -2;
        }
        if (errno != EINTR) return -2;
    }
}

PS_RTL int ps_fp_open(const PsStr& name, int flags, unsigned mode) {
#if defined(__APPLE__) && defined(__FTLC__)
    // The Pascal API exposes native open flags. FTLC's POSIX facade accepts
    // Linux values on all targets and translates them when entering Darwin.
    if (flags & ~0xe0f) { errno = EINVAL; return -1; }
    flags = (flags & 3) | ((flags & 4) ? O_NONBLOCK : 0) | ((flags & 8) ? O_APPEND : 0)
          | ((flags & 0x200) ? O_CREAT : 0) | ((flags & 0x400) ? O_TRUNC : 0)
          | ((flags & 0x800) ? O_EXCL : 0);
#endif
    return open(name.data(), flags, mode);
}
PS_RTL int ps_fp_close(int fd) { return close(fd); }
PS_RTL intptr_t ps_fp_read(int fd, void* p, size_t n) { return read(fd, p, n); }
PS_RTL intptr_t ps_fp_write(int fd, const void* p, size_t n) { return write(fd, p, n); }
PS_RTL int ps_fp_symlink(const char* target, const char* path) { return symlink(target, path); }
PS_RTL int ps_fp_chmod(const PsStr& path, unsigned mode) { return chmod(path.data(), mode); }
PS_RTL int ps_fp_unlink(const PsStr& path) { return unlink(path.data()); }
PS_RTL int ps_fp_pid() { return getpid(); }
PS_RTL int ps_fp_flock(int fd, int op) { return flock(fd, op); }
template<class T> int ps_fp_uname(T& out) {
#if defined(__APPLE__) && defined(__FTLC__)
    // The native record uses 256 bytes per field. FTLC's public uname
    // adapter truncates each string to the Linux field width.
    static_assert(sizeof(T) == 5*256);
    return __darwin_uname(&out);
#else
    static_assert(sizeof(T) == sizeof(struct utsname));
    return uname((struct utsname*)&out);
#endif
}

PS_RTL int ps_fp_readlink(const char* path, char* buffer, size_t count) {
    return (int)readlink(path, buffer, count);
}
template<class T> int ps_fp_stat_path(const PsStr& path, T* out, bool link) {
#if defined(__APPLE__) && defined(__FTLC__)
    // Pascal exposes the Darwin layout, while FTLC's stat uses the Linux ABI.
    static_assert(sizeof(T) == sizeof(struct __ftl_mac_stat));
    constexpr int darwin_cwd = -2, darwin_nofollow = 0x20;
    int rc = __darwin_fstatat(darwin_cwd, path.data(), out, link ? darwin_nofollow : 0);
    return (int)__ftl_sysret(__ftl_mac_ret(rc));
#else
    static_assert(sizeof(T) == sizeof(struct stat));
    return link ? lstat(path.data(), (struct stat*)out) : stat(path.data(), (struct stat*)out);
#endif
}
template<class T> int ps_fp_stat(const PsStr& path, T& out) {
    return ps_fp_stat_path(path, &out, false);
}
template<class T> int ps_fp_lstat(const PsStr& path, T* out) {
    return ps_fp_stat_path(path, out, true);
}
template<class T> int ps_fp_fstat(int fd, T& out) {
#if defined(__APPLE__) && defined(__FTLC__)
    static_assert(sizeof(T) == sizeof(struct __ftl_mac_stat));
    return (int)__ftl_sysret(__ftl_mac_ret(__darwin_fstat(fd, &out)));
#else
    static_assert(sizeof(T) == sizeof(struct stat));
    return fstat(fd, (struct stat*)&out);
#endif
}
