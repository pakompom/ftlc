#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cerrno>
#include <fenv.h>
#include <time.h>
#include <type_traits>
#include <sys/stat.h>
#include <sys/file.h>
#include <syslog.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <fnmatch.h>
#include <dlfcn.h>
#include <pthread.h>
#include <sched.h>

PS_RTL void ps_system_log(int priority, const PsStr& line) {
    syslog(priority, "%s", line.data());
}

template<class T> T ps_min(T a, T b) { return a < b ? a : b; }
template<class T> T ps_max(T a, T b) { return a > b ? a : b; }
template<class T> T ps_ensure_range(T v, T a, T b) { return v < a ? a : v > b ? b : v; }
PS_RTL int64_t ps_floor64(double v) { return ps_trunc(std::floor(v)); }
PS_RTL int64_t ps_ceil64(double v) { return ps_trunc(std::ceil(v)); }
PS_RTL int32_t ps_floor(double v) { return int32_t(ps_floor64(v)); }
PS_RTL int32_t ps_ceil(double v) { return int32_t(ps_ceil64(v)); }
inline uint8_t ps_random_byte() { return uint8_t(arc4random()); }
template<class T> uint8_t ps_isnan(T v) { return std::isnan(v); }
template<class T> uint8_t ps_isinfinite(T v) { return std::isinf(v); }
PS_RTL double ps_hypot(double x, double y) { return std::hypot(x,y); }
PS_RTL double ps_math_acos(double x) { return std::acos(x); }
PS_RTL double ps_math_asin(double x) { return std::asin(x); }
PS_RTL double ps_atan2(double y, double x) { return std::atan2(y,x); }
PS_RTL double ps_tan(double x) { return std::tan(x); }
PS_RTL float ps_sinh_single(float x) { return std::sinh(x); }
PS_RTL float ps_cosh_single(float x) { return std::cosh(x); }
PS_RTL float ps_tanh_single(float x) { return std::tanh(x); }
PS_RTL double ps_sinh(double x) { return std::sinh(x); }
PS_RTL double ps_cosh(double x) { return std::cosh(x); }
PS_RTL double ps_tanh(double x) { return std::tanh(x); }
PS_RTL double ps_asinh(double x) { return std::asinh(x); }
PS_RTL double ps_acosh(double x) { return std::acosh(x); }
PS_RTL double ps_atanh(double x) { return std::atanh(x); }
PS_RTL double ps_log2(double x) { return std::log2(x); }
PS_RTL double ps_log10(double x) { return std::log10(x); }
PS_RTL double ps_log1p(double x) { return std::log1p(x); }
PS_RTL double ps_expm1(double x) { return std::expm1(x); }
template<class T> void ps_sincos(double v, T& s, T& c) { s=std::sin(v); c=std::cos(v); }

// Darwin's system fenv.h exposes the trap bits through fenv_t instead
// of the GNU exception mask functions provided by FTLC and glibc.
PS_LOCAL int ps_enabled_traps() {
#if defined(__APPLE__) && !defined(__FTLC__)
    fenv_t env{};
    fegetenv(&env);
#if defined(__aarch64__)
    return (env.__fpcr >> 8) & FE_ALL_EXCEPT;
#else
    return ~(env.__mxcsr >> 7) & FE_ALL_EXCEPT;
#endif
#else
    return fegetexcept();
#endif
}
PS_LOCAL void ps_mask_traps(int disabled) {
#if defined(__APPLE__) && !defined(__FTLC__)
    fenv_t env{};
    fegetenv(&env);
#if defined(__aarch64__)
    env.__fpcr = (env.__fpcr & ~(FE_ALL_EXCEPT << 8)) | ((FE_ALL_EXCEPT & ~disabled) << 8);
#else
    env.__control = (env.__control & ~FE_ALL_EXCEPT) | disabled;
    env.__mxcsr = (env.__mxcsr & ~(FE_ALL_EXCEPT << 7)) | (disabled << 7);
#endif
    fesetenv(&env);
#else
    fedisableexcept(disabled);
    feenableexcept(FE_ALL_EXCEPT & ~disabled);
#endif
}
PS_RTL void ps_clear_exceptions(uint8_t raise_pending) {
    int pending = fetestexcept(FE_ALL_EXCEPT);
    feclearexcept(FE_ALL_EXCEPT);
    if (raise_pending) {
        int enabled = pending & ps_enabled_traps();
        if (enabled) feraiseexcept(enabled);
    }
}
PS_RTL uint8_t ps_get_round_mode() {
    int mode=fegetround();
    return mode==FE_DOWNWARD ? 1 : mode==FE_UPWARD ? 2 : mode==FE_TOWARDZERO ? 3 : 0;
}
PS_RTL uint8_t ps_set_round_mode(uint8_t mode) {
    uint8_t prior=ps_get_round_mode();
    int flags[]={FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO};
    if (mode<4) fesetround(flags[mode]);
    return prior;
}

// Pascal sets bits for masked exceptions, the host sets them for enabled traps.
PS_LOCAL constexpr int ps_fpu_flags[] = {FE_INVALID, 0, FE_DIVBYZERO, FE_OVERFLOW, FE_UNDERFLOW, FE_INEXACT};
template<class Mask> void ps_get_exceptions(Mask& flags) {
    flags = Mask{};
    int pending = fetestexcept(FE_ALL_EXCEPT);
    for (int i = 0; i < 6; ++i)
        if (pending & ps_fpu_flags[i]) flags.add(i);
}
template<class Mask> void ps_get_exception_mask(Mask& mask) {
    mask = Mask{};
    int enabled = ps_enabled_traps();
    for (int i = 0; i < 6; ++i)
        if (!(enabled & ps_fpu_flags[i])) mask.add(i);
}
template<class Mask> Mask ps_set_exception_mask(const Mask& mask) {
    Mask prev{};
    ps_get_exception_mask(prev);
    int disabled = FE_ALL_EXCEPT;
    for (int i = 0; i < 6; ++i)
        if (!mask.has(i)) disabled &= ~ps_fpu_flags[i];
    ps_mask_traps(disabled);
    return prev;
}

extern char** environ;
PS_RTL PsStr ps_getenv(const PsStr& name) { return PsStr(getenv(name.data())); }
PS_RTL int ps_env_count() {
    int count = 0;
    if (environ) while (environ[count]) ++count;
    return count;
}
PS_RTL PsStr ps_env_entry(int index) {
    char** entry = environ;
    if (!entry) return {};
    for (int i = 1; i < index && *entry; ++i) ++entry;
    return PsStr(*entry);
}
PS_RTL uint64_t ps_ticks() {
    struct timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return uint64_t(t.tv_sec)*1000 + t.tv_nsec/1000000;
}
PS_RTL void ps_sleep(uint32_t ms) {
    struct timespec t = {long(ms/1000), long(ms%1000)*1000000};
    while (nanosleep(&t,&t) && errno == EINTR) {}
}

PS_RTL PsStr ps_int_to_hex(int64_t n, int digits) {
    char buf[256];
    snprintf(buf, sizeof(buf), "%0*llX", ps_ensure_range(digits,1,255), (unsigned long long)n);
    return PsStr(buf);
}
PS_LOCAL bool ps_space(char c) { return (unsigned char)c <= 32; }
PS_LOCAL char ps_upper(char c) { return c >= 'a' && c <= 'z' ? c-32 : c; }
PS_RTL PsStr ps_trim_range(const PsStr& s, bool left, bool right) {
    intptr_t i=0, n=s.size();
    if (left) while (i<n && ps_space(s[i])) ++i;
    if (right) while (i<n && ps_space(s[n-1])) --n;
    return n-i == s.size() ? s : PsStr(s.data()+i,n-i);
}
PS_RTL PsStr ps_trim_left(const PsStr& s) { return ps_trim_range(s,true,false); }
PS_RTL PsStr ps_trim_right(const PsStr& s) { return ps_trim_range(s,false,true); }
PS_RTL PsStr ps_trim(const PsStr& s) { return ps_trim_range(s,true,true); }
// Reuse the input buffer if no character needs conversion.
PS_LOCAL PsStr ps_change_case(const PsStr& s, char first, char last) {
    intptr_t i=0, n=s.size();
    while (i<n && (s[i]<first || s[i]>last)) ++i;
    PsStr out = s;
    if (i==n) return out;
    ps_unique(out);
    for (char* p=out.data(); i<n; ++i)
        if (p[i]>=first && p[i]<=last) p[i] ^= 32;
    return out;
}
PS_RTL PsStr ps_lower_case(const PsStr& s) { return ps_change_case(s,'A','Z'); }
PS_RTL PsStr ps_upper_case(const PsStr& s) { return ps_change_case(s,'a','z'); }

// Move a contiguous range by rotating bytes without changing reference counts.
PS_RTL void ps_move_items(void* items, intptr_t size, intptr_t from, intptr_t to, intptr_t count) {
    if (from == to || count <= 0) return;
    char small[256], *p = (char*)items;
    size_t bytes = size_t(count * size);
    char* held = bytes <= sizeof(small) ? small : (char*)ps_malloc(bytes);
    if (!held) throw std::bad_alloc();
    memcpy(held, p + from * size, bytes);
    if (from < to) memmove(p + from * size, p + (from + count) * size, size_t((to - from) * size));
    else memmove(p + (to + count) * size, p + to * size, size_t((from - to) * size));
    memcpy(p + to * size, held, bytes);
    if (held != small) ps_dealloc(held);
}
PS_RTL int ps_compare_str(const PsStr& a, const PsStr& b) { return a.compare(b); }
// Simple one-code-unit case pairs for the Latin, Greek and Cyrillic
// alphabets. Preserve unmatched code units, including surrogate pairs.
PS_LOCAL char16_t ps_wide_case(char16_t c,bool upper) {
    int u=upper ? c-32 : c;
    if ((u>='A' && u<='Z') || (u>=0xc0 && u<=0xde && u!=0xd7) ||
        (u>=0x391 && u<=0x3ab && u!=0x3a2) || (u>=0x410 && u<=0x42f))
        return char16_t(upper ? u : u+32);
    if (upper && c>=0x450 && c<=0x45f) return c-80;
    if (!upper && c>=0x400 && c<=0x40f) return c+80;
    if (upper && c==0x3c2) return 0x3a3;
    if (upper && c==0xff) return 0x178;
    if (!upper && c==0x178) return 0xff;
    if ((c>=0x100 && c<=0x12f) || (c>=0x132 && c<=0x137) || (c>=0x14a && c<=0x177))
        return char16_t((c & ~1) | !upper);
    if ((c>=0x139 && c<=0x148) || (c>=0x179 && c<=0x17e))
        return char16_t((((c-1) & ~1) | !upper)+1);
    return c;
}
PS_LOCAL PsWide ps_wide_case_copy(PsWide s,bool upper) {
    ps_unique(s);
    for (intptr_t i=0; i<s.size(); ++i) s.data()[i]=ps_wide_case(s[i],upper);
    return s;
}
PS_RTL char16_t ps_wide_lower_char(char16_t c) { return ps_wide_case(c,false); }
PS_RTL PsWide ps_wide_lower(const PsWide& s) { return ps_wide_case_copy(s,false); }
PS_RTL PsWide ps_wide_upper(const PsWide& s) { return ps_wide_case_copy(s,true); }
PS_RTL int ps_wide_compare(const PsWide& a,const PsWide& b) { return a.compare(b); }
PS_RTL int ps_wide_compare_text(const PsWide& a,const PsWide& b) {
    if (a.data() == b.data()) return 0;
    intptr_t n = a.size(), m = b.size();
    for (intptr_t i = 0; i < ps_min(n,m); ++i) {
        if (a[i] == b[i]) continue;
        char16_t x = ps_wide_case(a[i],true), y = ps_wide_case(b[i],true);
        if (x != y) return x < y ? -1 : 1;
    }
    return (n > m) - (n < m);
}
PS_RTL char* ps_strplcopy(char* dest,const PsStr& s,intptr_t limit) {
    intptr_t bytes=ps_min(s.size(),ps_max(limit,intptr_t(0)));
    if (bytes) memmove(dest,s.data(),bytes);
    dest[bytes]=0;
    return dest;
}
template<bool ansi> int ps_compare_case(const PsStr& a, const PsStr& b) {
    intptr_t n=ps_min(a.size(),b.size());
    for (intptr_t i=0; i<n; ++i) {
        // ASCII keys need no allocation, even for locale-aware string lists.
        if constexpr (ansi)
            if ((a[i] | b[i]) & 128) return ps_wide_compare_text(PsWide(a), PsWide(b));
        int diff = (unsigned char)ps_upper(a[i]) - (unsigned char)ps_upper(b[i]);
        if (diff) return ansi ? (diff > 0 ? 1 : -1) : diff;
    }
    return (a.size()>b.size()) - (a.size()<b.size());
}
PS_RTL int ps_compare_text(const PsStr& a, const PsStr& b) { return ps_compare_case<false>(a,b); }
PS_RTL int ps_ansi_compare_text(const PsStr& a, const PsStr& b) { return ps_compare_case<true>(a,b); }

// Decimal uses the signed destination range. Hex, binary and octal can
// describe an entire bit pattern, e.g. $FFFFFFFF for a 32-bit Integer.
template<class I> uint8_t ps_try_int(const PsStr& s, I& out) {
    intptr_t i=0, n=s.size();
    while (i<n && (s[i]==' ' || s[i]=='\t')) ++i;
    bool neg=s[i]=='-';
    if (neg || s[i]=='+') ++i;
    int base=10;
    if (s[i]=='$') { base=16; ++i; }
    else if (s[i]=='%') { base=2; ++i; }
    else if (s[i]=='&') { base=8; ++i; }
    else if (s[i]=='0' && ps_upper(s[i+1])=='X') { base=16; i+=2; }
    else if (ps_upper(s[i])=='X') { base=16; ++i; }
    if (i>=n || !s[i]) return false;
    uint64_t high = uint64_t(1) << (sizeof(I)*8-1);
    uint64_t limit = neg ? high : base == 10 ? high-1 : high+(high-1);
    if constexpr (std::is_unsigned_v<I>) {
        if (neg) return false;
        limit=high+(high-1);
    }
    uint64_t value=0;
    for (; i<n && s[i]; ++i) {
        char c=ps_upper(s[i]);
        int digit=c>='0' && c<='9' ? c-'0' : c>='A' && c<='F' ? c-'A'+10 : 16;
        if (digit>=base || value>(limit-digit)/base) return false;
        value=value*base+digit;
    }
    out=I(neg ? 0-value : value);
    return true;
}
PS_RTL uint8_t ps_try_float(PsStr s, double& out,char separator='.') {
    if (separator!='.') {
        for (intptr_t i=0; i<s.size() && s[i]; ++i) {
            if (s[i]=='.') return false;
            if (s[i]==separator) s.write(i)='.';
        }
    }
    const char* digits=s.data();
    while (*digits==' ' || *digits=='-' || *digits=='+') ++digits;
    if (digits[0]=='0' && (digits[1]|32)=='x') return false; // C also reads hexadecimal
    char* end=nullptr;
    errno=0;
    double v=strtod(s.data(), &end);
    // strtod also reports ERANGE for subnormals and underflow to zero.
    if (end==s.data() || (errno==ERANGE && !std::isfinite(v))) return false;
    if (*end) {
        while (*end==' ') ++end;
        if (end!=s.data()+s.size()) return false;
    }
    out=v;
    return true;
}

// An element of "array of const": the type tag, then a value or an address.
template<class R, class T> R ps_vararg(intptr_t kind, const T& value) {
    static_assert(sizeof(R) == 16);
    struct { intptr_t kind; void* data; } item{kind, nullptr};
    memcpy(&item.data, &value, sizeof(T));
    return std::bit_cast<R>(item);
}
template<class R, class T> R ps_vararg_at(intptr_t kind, const T& value) { return ps_vararg<R>(kind, &value); }

// SysUtils operates on file descriptors. A THandleStream borrows the
// descriptor whereas a TFileStream owns it.
PS_RTL int ps_os_error() { return errno; }
PS_RTL PsStr ps_os_message(int n) { return PsStr(strerror(n)); }
PS_RTL int ps_file_open_impl(const PsStr& path, int mode, bool create, int rights) {
    int flags = create ? O_CREAT | O_RDWR : mode & 3;
    int fd = open(path.data(),flags,rights);
    if (fd<0) return -1;
    // Take the requested advisory lock before truncating an existing file.
    int share=mode & 0x70;
    int lock=share==0x10 ? LOCK_EX : share==0x20 ? LOCK_SH : 0;
    if ((lock && flock(fd,lock|LOCK_NB)<0) || (create && ftruncate(fd,0)<0)) {
        int error=errno;
        close(fd);
        errno=error;
        return -1;
    }
    return fd;
}
PS_RTL int ps_file_open(const PsStr& name,int mode) { return ps_file_open_impl(name,mode,false,0); }
PS_RTL int ps_file_create(const PsStr& name,int share,int rights) {
    return ps_file_open_impl(name,share,true,rights);
}
PS_RTL void ps_file_close(int fd) { close(fd); }
PS_RTL uint8_t ps_file_flush(int fd) { return fsync(fd)==0; }
PS_RTL uint8_t ps_file_truncate(int fd,int64_t size) { return ftruncate(fd,size)==0; }
PS_RTL int ps_file_read(int fd,void* p,int n) { return n<0 ? -1 : int(read(fd,p,n)); }
PS_RTL int ps_file_write(int fd,const void* p,int n) { return n<0 ? -1 : int(write(fd,p,n)); }
PS_RTL int64_t ps_file_seek(int fd,int64_t offset,int origin) { return lseek(fd,offset,origin); }

// FilePos, FileSize, Seek and block I/O count records at the opened width.
// Typed Read and Write always transfer one value of the declared element type.
struct PsBinaryFile {
    int fd = 0, mode = 0;
    int64_t width = 0;
    unsigned char reserved[64]{}, user[32]{};
    char16_t name[256]{};
    PsWide full_name;
    bool opened() const { return mode >= ps_fm_input && mode <= ps_fm_inout; }
};
static_assert(sizeof(PsBinaryFile) == 632);
#if defined(PS_IMPORT_RUNTIME) && PS_IMPORT_RUNTIME
extern uint8_t ps_filemode;
#else
uint8_t ps_filemode = 2;
#endif
PS_RTL void ps_assign(PsBinaryFile& file, const PsStr& path) {
    file = PsBinaryFile{};
    file.fd = -1;
    file.mode = ps_fm_closed;
    ps_set_path(file, path);
}
PS_RTL void ps_close(PsBinaryFile& file, bool check) {
    if (ps_io_pending(check)) return;
    if (!file.opened()) { ps_io_fail(103, check); return; }
    int failed = close(file.fd);
    file.mode = ps_fm_closed;
    if (failed) ps_io_fail(101, check);
}
PS_RTL void ps_binary_open(PsBinaryFile& file, int64_t width, bool create, bool check) {
    if (ps_io_pending(check)) return;
    if (!file.mode) { ps_io_fail(102, check); return; }
    if (file.opened()) ps_close(file, check);
    if (ps_ioerror) return;
    if (width <= 0 || width > INT32_MAX) { ps_io_fail(2, check); return; }
    file.width = width;
    int mode = create ? 2 : ps_filemode;
    file.fd = ps_file_open_impl(ps_file_path(file), mode, create, 0666);
    if (file.fd < 0) ps_io_fail(errno == ENOENT ? 2 : 5, check);
    else file.mode = ps_fm_input + (mode & 3);
}
PS_RTL int64_t ps_records(PsBinaryFile& file, bool size, bool check) {
    if (ps_io_pending(check)) return 0;
    if (!file.opened()) { ps_io_fail(103, check); return 0; }
    struct stat st;
    int64_t bytes = size ? (fstat(file.fd,&st) ? -1 : st.st_size) : lseek(file.fd,0,SEEK_CUR);
    if (bytes < 0 || file.width <= 0) { ps_io_fail(100, check); return 0; }
    return bytes / file.width;
}
PS_RTL bool ps_eof(PsBinaryFile& file, bool, bool check) {
    return ps_records(file,true,check) <= ps_records(file,false,check);
}
PS_RTL void ps_seek(PsBinaryFile& file, int64_t pos, bool check) {
    if (ps_io_pending(check)) return;
    if (!file.opened()) { ps_io_fail(103, check); return; }
    if (pos < 0 || file.width <= 0 || pos > INT64_MAX/file.width || lseek(file.fd,pos*file.width,SEEK_SET) < 0)
        ps_io_fail(100, check);
}
PS_RTL int64_t ps_transfer(PsBinaryFile& file, const void* data, int64_t count, int64_t width,
                           bool writing, bool exact, bool check) {
    if (ps_io_pending(check)) return 0;
    if (!file.opened()) { ps_io_fail(103, check); return 0; }
    if (width <= 0 || count < 0 || count > INT64_MAX/width) { ps_io_fail(writing ? 101 : 100, check); return 0; }
    size_t bytes = count * width;
    ps_nonnull(data, bytes != 0);
    auto done = writing ? write(file.fd,data,bytes) : read(file.fd,(void*)data,bytes);
    if (done < 0) {
        ps_io_fail(errno == EBADF ? (writing ? 105 : 104) : (writing ? 101 : 100), check);
        return 0;
    }
    if (exact && size_t(done) != bytes) ps_io_fail(writing ? 101 : 100, check);
    return done / width;
}
PS_RTL int64_t ps_block(PsBinaryFile& file, const void* data, int64_t count,
                        bool writing, bool exact, bool check) {
    return ps_transfer(file, data, count, file.width, writing, exact, check);
}
template<class T> void ps_write_record(PsBinaryFile& file, const T& value, bool check) {
    ps_transfer(file, &value, 1, sizeof(T), true, true, check);
}
template<class T> void ps_read_record(PsBinaryFile& file, T& value, bool check) {
    ps_transfer(file, &value, 1, sizeof(T), false, true, check);
}
// Operations on closed files and directories only record their status.
PS_LOCAL void ps_file_status(int failed) {
    if (failed) ps_io_fail(errno == ENOENT ? 2 : errno == ENOTDIR ? 3 : errno == EEXIST || errno == EACCES || errno == ENOTEMPTY ? 5 : 101, false);
}
template<class F> bool ps_require_closed(const F& file) {
    if (ps_io_pending(false)) return false;
    if (file.mode == ps_fm_closed) return true;
    ps_io_fail(102,false);
    return false;
}
template<class F> void ps_erase(F& file) {
    if (ps_require_closed(file)) ps_file_status(unlink(ps_file_path(file).data()));
}
template<class F> void ps_rename(F& file, const PsStr& name) {
    if (!ps_require_closed(file)) return;
    int failed = rename(ps_file_path(file).data(), name.data());
    ps_file_status(failed);
    if (!failed) ps_set_path(file, name);
}
PS_RTL void ps_truncate(PsBinaryFile& file) {
    if (ps_io_pending(false)) return;
    if (!file.opened()) ps_io_fail(103, false);
    else ps_file_status(ftruncate(file.fd, lseek(file.fd, 0, SEEK_CUR)));
}
PS_RTL void ps_mkdir(const PsStr& path) { if (!ps_io_pending(false)) ps_file_status(mkdir(path.data(), 0777)); }
PS_RTL void ps_rmdir(const PsStr& path) { if (!ps_io_pending(false)) ps_file_status(rmdir(path.data())); }
PS_RTL void ps_chdir(const PsStr& path) { if (!ps_io_pending(false)) ps_file_status(chdir(path.data())); }
PS_RTL uint8_t ps_file_exists(const PsStr& path) {
    struct stat s;
    return stat(path.data(),&s)==0 && !S_ISDIR(s.st_mode);
}
PS_RTL uint8_t ps_directory_exists(const PsStr& path) {
    struct stat s;
    return stat(path.data(),&s)==0 && S_ISDIR(s.st_mode);
}
PS_RTL uint8_t ps_try_file_age(const PsStr& path,int64_t& stamp,uint8_t follow) {
    struct stat s;
    if ((follow ? stat(path.data(),&s) : lstat(path.data(),&s)) != 0 || S_ISDIR(s.st_mode)) return false;
    stamp = s.st_mtime;
    return true;
}
PS_RTL int64_t ps_file_age(const PsStr& path) {
    int64_t stamp;
    return ps_try_file_age(path,stamp,true) ? stamp : -1;
}
PS_RTL int ps_file_set_date(const PsStr& path, int64_t age) {
    timespec times[2] = {{age,0},{age,0}};
    return utimensat(AT_FDCWD,path.data(),times,0) ? errno : 0;
}
PS_RTL int64_t ps_file_get_date(int fd) {
    struct stat s;
    return fstat(fd,&s)==0 ? s.st_mtime : -1;
}
PS_RTL int ps_file_set_handle_date(int fd, int64_t age) {
    timespec times[2] = {{age,0},{age,0}};
    return futimens(fd,times) ? errno : 0;
}
enum { ps_fa_readonly = 1, ps_fa_hidden = 2, ps_fa_directory = 16, ps_fa_archive = 32, ps_fa_symlink = 1024 };
PS_LOCAL int ps_attributes(int dir, const char* path, const struct stat& st) {
    const char* slash = dir == AT_FDCWD ? strrchr(path,'/') : nullptr;
    const char* file = slash ? slash + 1 : path;
    int attrs = ps_fa_archive;
    if (file[0]=='.' && strcmp(file,".") && strcmp(file,"..")) attrs |= ps_fa_hidden;
    if (!(st.st_mode & 0222)) attrs |= ps_fa_readonly;
    if (S_ISLNK(st.st_mode)) {
        // Preserve the link's timestamp and size even for directory links.
        struct stat target;
        attrs |= ps_fa_symlink;
        if (!fstatat(dir,path,&target,0) && S_ISDIR(target.st_mode)) attrs |= ps_fa_directory;
    } else if (S_ISDIR(st.st_mode)) attrs |= ps_fa_directory;
    return attrs;
}
PS_RTL int ps_file_attributes(const PsStr& path) {
    struct stat s;
    if (lstat(path.data(),&s)<0) return -1;
    return ps_attributes(AT_FDCWD,path.data(),s);
}
PS_RTL uint8_t ps_create_dir(const PsStr& path) { return mkdir(path.data(),0777)==0; }
PS_RTL uint8_t ps_remove_dir(const PsStr& path) { return rmdir(path.data())==0; }
PS_RTL uint8_t ps_delete_file(const PsStr& path) { return unlink(path.data())==0; }
PS_RTL uint8_t ps_rename_file(const PsStr& a,const PsStr& b) { return rename(a.data(),b.data())==0; }
PS_RTL uint8_t ps_set_current_dir(const PsStr& path) { return chdir(path.data())==0; }
PS_RTL PsStr ps_current_dir() {
    PsStr p;
    for (intptr_t n=256; n<=1048576; n*=2) {
        p.resize(n);
        if (getcwd(p.data(),n)) { p.resize(strlen(p.data())); return p; }
        if (errno!=ERANGE) break;
    }
    return PsStr();
}

// Normalize lexically because realpath requires the path to exist.
PS_LOCAL PsStr ps_expand_path(PsStr p,const PsStr* base) {
    auto separator = [](char c) { return c=='/' || c=='\\'; };
    if (p[0]=='~' && (p.size()==1 || separator(p[1]))) {
        if (const char* home=getenv("HOME")) p=PsStr(home)+ps_copy(p,2);
    }
    if (!separator(p[0])) p=(base ? *base : ps_current_dir())+PsStr("/")+p;
    PsStr r;
    r.resize(p.size()+1);
    char* dest=r.data();
    intptr_t prefix=separator(p[0]) ? 1 : 0;
    intptr_t len=prefix, root=len, i=0;
    dest[0]='/';
    while (i<p.size()) {
        if (separator(p[i])) { ++i; continue; }
        intptr_t start=i;
        while (i<p.size() && !separator(p[i])) ++i;
        intptr_t n=i-start;
        if (n==1 && p[start]=='.') continue;
        bool parent=n==2 && p[start]=='.' && p[start+1]=='.';
        if (parent && (len>root || prefix)) {
            while (len>root && dest[--len]!='/') {}
        } else {
            if (len>prefix) dest[len++]='/';
            memcpy(dest+len,p.data()+start,n);
            len+=n;
            // A relative base may start with unresolved parent segments.
            if (parent) root=len;
        }
    }
    if (len>prefix && separator(p[p.size()-1])) dest[len++]='/';
    r.resize(len);
    return r;
}
PS_RTL PsStr ps_expand_file_name(const PsStr& p) { return ps_expand_path(p,nullptr); }
PS_RTL PsStr ps_expand_file_name_at(const PsStr& p,const PsStr& base) {
    return ps_expand_path(p,&base);
}

struct PsSearch {
    DIR* dir;
    PsStr mask;
    int include;
};
PS_RTL void* ps_find_open(const PsStr& path,int attr) {
    intptr_t i=path.size();
    while (i>0 && path[i-1]!='/') --i;
    PsStr directory=ps_copy(path,1,i);
    DIR* dir=opendir(i ? directory.data() : ".");
    if (!dir) return nullptr;
    return new PsSearch{dir,ps_copy(path,i+1),attr};
}
PS_RTL int ps_find_next(void* ctx,PsStr& name,int32_t& attr,int64_t& size,int64_t& modified) {
    auto* search=(PsSearch*)ctx;
    if (!search) return -1;
    int dir = dirfd(search->dir);
    int flags = search->include & ps_fa_symlink ? AT_SYMLINK_NOFOLLOW : 0;
    while (auto* e=readdir(search->dir)) {
        if (fnmatch(search->mask.data(),e->d_name,0)) continue;
        struct stat st;
        if (fstatat(dir,e->d_name,&st,flags) < 0) continue;
        attr=ps_attributes(dir,e->d_name,st);
        if (attr & ~search->include & (ps_fa_directory|ps_fa_hidden)) continue;
        size=st.st_size;
        modified=st.st_mtime;
        name=PsStr(e->d_name);
        return 0;
    }
    return -1;
}
PS_RTL void ps_find_close(void* ctx) {
    auto* search=(PsSearch*)ctx;
    if (search) { closedir(search->dir); delete search; }
}

PS_RTL uintptr_t ps_load_library(const PsStr& name) { return uintptr_t(dlopen(name.data(),RTLD_LAZY)); }
PS_RTL uintptr_t ps_safe_load_library(const PsStr& name) {
    fenv_t saved{};
    bool restore = fegetenv(&saved) == 0;
    uintptr_t handle = ps_load_library(name);
    if (restore) fesetenv(&saved);
    return handle;
}
PS_RTL void* ps_get_proc(uintptr_t h,const PsStr& name) { return dlsym((void*)h,name.data()); }
PS_RTL uint8_t ps_unload_library(uintptr_t h) { return h && dlclose((void*)h)==0; }

// TDateTime stores an integer day count from 1899-12-30. The magnitude
// of the fractional part is the time of day, including for negative dates.
static constexpr int64_t ps_day_ms=86400000;
PS_LOCAL int64_t ps_epoch_ms(double value) {
    if (!(value>-693594.0 && value<2958466.0)) return 0;
    double days=std::trunc(value);
    return (int64_t(days)-25569)*ps_day_ms+
           int64_t(std::round(std::fabs(value-days)*ps_day_ms));
}
PS_LOCAL double ps_serial_date(int64_t ms) {
    int64_t days=ms/ps_day_ms+25569, rest=ms%ps_day_ms;
    if (rest<0) { --days; rest+=ps_day_ms; }
    return double(days)+(days<0 ? -rest : rest)/double(ps_day_ms);
}
PS_LOCAL time_t ps_whole_seconds(int64_t ms) {
    return ms/1000 - (ms%1000<0);
}
PS_LOCAL int64_t ps_local_seconds(time_t utc) {
    struct tm t{};
    localtime_r(&utc,&t);
    return timegm(&t);
}
PS_RTL int64_t ps_date_to_unix(double value,uint8_t utc) {
    time_t seconds=ps_whole_seconds(ps_epoch_ms(value));
    if (utc) return seconds;
    struct tm t{};
    gmtime_r(&seconds,&t);
    t.tm_isdst=-1;
    return mktime(&t);
}
PS_RTL double ps_unix_to_date(int64_t seconds,uint8_t utc) {
    return ps_serial_date((utc ? seconds : ps_local_seconds(seconds))*1000);
}
PS_LOCAL double ps_read_clock(bool utc) {
    struct timespec t{};
    clock_gettime(CLOCK_REALTIME,&t);
    return ps_serial_date((utc ? t.tv_sec : ps_local_seconds(t.tv_sec))*1000+t.tv_nsec/1000000);
}
PS_RTL double ps_now() { return ps_read_clock(false); }
PS_RTL double ps_now_utc() { return ps_read_clock(true); }
PS_RTL int ps_compare_date(double a,double b) {
    int64_t x=ps_epoch_ms(a), y=ps_epoch_ms(b);
    return (x>y)-(x<y);
}
PS_RTL uint8_t ps_try_date(uint16_t year,uint16_t month,uint16_t day,double& result) {
    if (year<1 || year>9999 || month<1 || month>12 || day<1 || day>31) return false;
    struct tm t{};
    t.tm_year=year-1900;
    t.tm_mon=month-1;
    t.tm_mday=day;
    time_t seconds=timegm(&t);
    if (t.tm_mday!=day) return false;
    result=ps_unix_to_date(seconds,true);
    return true;
}
PS_RTL void ps_decode_date(double value,uint16_t& year,uint16_t& month,uint16_t& day) {
    time_t seconds=ps_date_to_unix(value,true);
    struct tm t{};
    gmtime_r(&seconds,&t);
    year=t.tm_year+1900;
    month=t.tm_mon+1;
    day=t.tm_mday;
}
PS_RTL void ps_decode_time(double value,uint16_t& hour,uint16_t& minute,uint16_t& second,uint16_t& ms) {
    int64_t t=ps_epoch_ms(value)%ps_day_ms;
    if (t<0) t+=ps_day_ms;
    hour=t/3600000;
    minute=t/60000%60;
    second=t/1000%60;
    ms=t%1000;
}
PS_RTL int ps_day_of_week(double value) {
    time_t seconds=ps_date_to_unix(value,true);
    struct tm t{};
    gmtime_r(&seconds,&t);
    return t.tm_wday+1;
}
inline void ps_prefetch(const void* data) { __builtin_prefetch(data); }

struct PsEvent {
    pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
    bool signaled = false;
};
PS_RTL void* ps_event_create() { return new PsEvent{}; }
PS_RTL void ps_event_destroy(void* event) {
    auto* e = (PsEvent*)event;
    pthread_cond_destroy(&e->cond);
    pthread_mutex_destroy(&e->mutex);
    delete e;
}
PS_RTL void ps_event_set(void* event) {
    auto* e = (PsEvent*)event;
    pthread_mutex_lock(&e->mutex);
    e->signaled = true;
    pthread_cond_signal(&e->cond);
    pthread_mutex_unlock(&e->mutex);
}
PS_RTL void ps_event_reset(void* event) {
    auto* e = (PsEvent*)event;
    pthread_mutex_lock(&e->mutex);
    e->signaled = false;
    pthread_mutex_unlock(&e->mutex);
}
PS_LOCAL timespec ps_deadline(int ms) {
    timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_nsec += (ms % 1000) * 1000000;
    t.tv_sec += ms / 1000 + t.tv_nsec / 1000000000;
    t.tv_nsec %= 1000000000;
    return t;
}
PS_RTL uint8_t ps_event_wait(void* event, int timeout) {
    auto* e = (PsEvent*)event;
    pthread_mutex_lock(&e->mutex);
    timespec until{};
    if (!e->signaled && timeout > 0) until = ps_deadline(timeout);
    while (!e->signaled && timeout) {
        int status = timeout < 0 ? pthread_cond_wait(&e->cond, &e->mutex)
                                 : pthread_cond_timedwait(&e->cond, &e->mutex, &until);
        if (status != 0) break;
    }
    bool ready = e->signaled;
    e->signaled = false;
    pthread_mutex_unlock(&e->mutex);
    return ready;
}

void ps_report_exception(const PsException& ex);
struct PsThreadCall {
    int64_t (*run)(void*);
    void* arg;
    void* ready;
    pthread_t id{};
    PsThreadCall* next = nullptr;
};
// Keep native handles valid for joins and GetCurrentThreadID while a new
// thread waits for ResumeThread. Running threads never enter this list.
#if defined(PS_IMPORT_RUNTIME) && PS_IMPORT_RUNTIME
extern std::mutex ps_paused_lock;
extern PsThreadCall* ps_paused;
#else
std::mutex ps_paused_lock;
PsThreadCall* ps_paused = nullptr;
#endif
PS_LOCAL void* ps_thread_call(void* p) {
    auto* task = (PsThreadCall*)p;
    if (task->ready) {
        ps_event_wait(task->ready, -1);
        ps_event_destroy(task->ready);
    }
    auto run = task->run;
    void* arg = task->arg;
    delete task;
    if (!run) return nullptr;
    try {
        return (void*)(intptr_t)run(arg);
    } catch (const PsException& ex) {
        ps_report_exception(ex);
        ps_halt(217);
    }
}
// Instantiate the pthread_create calls only when used. Taking the entry
// point's address otherwise retains its callback wrapper in every program.
template<class F> uint64_t ps_begin_thread(F run, void* arg, uintptr_t stack, uint8_t paused) {
    pthread_attr_t attr;
    if (pthread_attr_init(&attr)) return 0;
    if (stack && pthread_attr_setstacksize(&attr, stack)) {
        pthread_attr_destroy(&attr);
        return 0;
    }
    auto* task = new PsThreadCall{run, arg, paused ? ps_event_create() : nullptr};
    pthread_t id;
    int status = pthread_create(&id, &attr, ps_thread_call, task);
    pthread_attr_destroy(&attr);
    if (status) {
        if (task->ready) ps_event_destroy(task->ready);
        delete task;
        return 0;
    }
    if (paused) {
        std::lock_guard<std::mutex> guard(ps_paused_lock);
        task->id = id;
        task->next = ps_paused;
        ps_paused = task;
    }
    return uintptr_t(id);
}
PS_LOCAL bool ps_release_thread(uint64_t id, bool cancel) {
    std::lock_guard<std::mutex> guard(ps_paused_lock);
    for (auto** slot = &ps_paused; *slot; slot = &(*slot)->next) {
        auto* task = *slot;
        if (uintptr_t(task->id) != id) continue;
        *slot = task->next;
        if (cancel) {
            pthread_detach(task->id);
            task->run = nullptr;
        }
        ps_event_set(task->ready);
        return true;
    }
    return false;
}
PS_RTL uint32_t ps_resume_thread(uint64_t id) { return ps_release_thread(id, false) ? 1 : uint32_t(-1); }
PS_RTL uint32_t ps_kill_thread(uint64_t id) {
    if (!id) return uint32_t(-1);
    if (ps_release_thread(id, true)) return 0;
    int status = pthread_cancel((pthread_t)id);
    if (!status) pthread_detach((pthread_t)id);
    return status;
}
PS_RTL void ps_thread_yield() { sched_yield(); }
PS_RTL uint32_t ps_join_thread(uint64_t id, int timeout) {
    void* result;
    if (!id) return uint32_t(-1);
#if defined(__FTLC__) || defined(__linux__)
    if (timeout > 0) {
        auto until = ps_deadline(timeout);
        if (pthread_timedjoin_np((pthread_t)id, &result, &until)) return uint32_t(-1);
        return uint32_t(uintptr_t(result));
    }
#endif
    // Native Darwin pthreads only support an untimed join.
    if (pthread_join((pthread_t)id, &result)) return uint32_t(-1);
    return uint32_t(uintptr_t(result));
}

struct PsThread {
    pthread_t id{};
    std::mutex startup;
    PsMethod<void(*)(void*)> run;
    PsObject* failure = nullptr;
    bool stopped = false, finished = false, joined = false, free_on_terminate = false;
};

PS_RTL uint8_t ps_thread_auto_free(void* state) {
    return __atomic_load_n(&((PsThread*)state)->free_on_terminate,__ATOMIC_ACQUIRE);
}
PS_RTL void ps_thread_set_auto_free(void* state,uint8_t value) {
    __atomic_store_n(&((PsThread*)state)->free_on_terminate,value,__ATOMIC_RELEASE);
}
PS_LOCAL void* ps_thread_entry(void* arg) {
    auto* t=(PsThread*)arg;
    // The creator must finish setting the handle and priority before
    // Execute can release both the Pascal object and its native state.
    { std::lock_guard<std::mutex> ready(t->startup); }
    try {
        t->run();
    } catch (PsException& e) {
        // WaitFor exposes FatalException until the owning thread is freed.
        t->failure=e.object;
        e.object=nullptr;
    }
    bool release = ps_thread_auto_free(t);
    __atomic_store_n(&t->finished,true,__ATOMIC_RELEASE);
    if (release) {
        pthread_detach(t->id);
        t->joined = true;
        ps_free((PsObject*)t->run.data);
    }
    return nullptr;
}
PS_RTL void* ps_thread_new() { return new PsThread{}; }
// CurrentThread also wraps the main thread and foreign pthreads. The
// creating thread owns that wrapper and must never try to join itself.
struct PsExternalThread {
    PsObject* object;
    ~PsExternalThread() { ps_free(object); }
};
PS_RTL void ps_thread_attach(void* state, PsObject* object) {
    auto* t = (PsThread*)state;
    t->id = pthread_self();
    t->joined = true;
    static thread_local PsExternalThread owner;
    owner.object = object;
}
PS_RTL void ps_thread_stop(void* state) {
    __atomic_store_n(&((PsThread*)state)->stopped,true,__ATOMIC_RELEASE);
}
PS_RTL uint8_t ps_thread_stopped(void* state) {
    return __atomic_load_n(&((PsThread*)state)->stopped,__ATOMIC_ACQUIRE);
}
PS_RTL uint8_t ps_thread_finished(void* state) {
    return __atomic_load_n(&((PsThread*)state)->finished,__ATOMIC_ACQUIRE);
}
PS_RTL PsObject* ps_thread_failure(void* state) {
    return ps_thread_finished(state) ? ((PsThread*)state)->failure : nullptr;
}
PS_RTL uintptr_t ps_thread_id(void* state) { return uintptr_t(((PsThread*)state)->id); }
PS_RTL void ps_thread_priority(void* state,int value) {
    auto* t=(PsThread*)state;
    if (!t->id || t->joined) return;
    int policy;
    struct sched_param param{};
    if (pthread_getschedparam(t->id,&policy,&param)!=0) return;
    int lo=sched_get_priority_min(policy), hi=sched_get_priority_max(policy);
    // Normal scheduling policies on Unix may expose only priority zero.
    if (lo<0 || hi<=lo) return;
    param.sched_priority=lo+(hi-lo)*value/6;
    pthread_setschedparam(t->id,policy,&param);
}
template<class F> uint8_t ps_thread_start(void* state, F run, int priority) {
    auto* t=(PsThread*)state;
    std::lock_guard<std::mutex> guard(t->startup);
    if (t->id) return false;
    t->run=run;
    if (pthread_create(&t->id,nullptr,ps_thread_entry,t)!=0) {
        t->id = {};
        return false;
    }
    if (priority >= 0) ps_thread_priority(t,priority);
    return true;
}
PS_RTL uint8_t ps_thread_wait(void* state) {
    auto* t=(PsThread*)state;
    if (!t->id || t->joined) return true;
    t->joined=pthread_join(t->id,nullptr)==0;
    return t->joined;
}
PS_RTL void ps_thread_dispose(void* state) {
    auto* t=(PsThread*)state;
    if (!t) return;
    ps_thread_stop(t);
    if (!ps_thread_wait(t)) std::abort();
    ps_free(t->failure);
    delete t;
}
