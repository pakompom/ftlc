import subprocess

from separate_support import check


def test_shared_indices(compiler, work):
    # A shift shared by several word addresses can fold into all of them.
    # A byte load sharing the same shift needs the actual byte offset.
    (work / "index.c").write_text("""
__attribute__((noinline)) int words(int *a, int *b, int *c, unsigned i) {
    c[i] = a[i] + b[i];
    return c[i] + c[0];
}
__attribute__((noinline)) int mixed(int *a, int *b, char *bytes, unsigned i) {
    return a[i] + b[i] + bytes[4L*i];
}
int main(int argc, char **argv) {
    int a[] = {7, 11}, b[] = {13, 17}, c[] = {3, 0};
    char bytes[] = "12345";
    unsigned i = argc & 1;
    return words(a, b, c, i) != 31 || c[1] != 28 || mixed(a, b, bytes, i) != 28 + '5';
}
""")
    check(compiler, work, ["index.c"], 1, "")


def test_constant_copies(compiler, work):
    # Check unaligned tails, including a partial chunk after the loop.
    # Keep both original pointers and a runtime value live across the copy.
    (work / "copy.cpp").write_text("""
template<int N> struct Bytes { unsigned char data[N]; };
template<int N> struct Box { unsigned char left; Bytes<N> bytes; unsigned char right; };
template<int N> __attribute__((noinline)) int copy(Bytes<N>* d, const Bytes<N>* s, int k) {
    *d = *s;
    return d->data[k] + s->data[k] + k;
}
template<int N> bool ok(int k) {
    Box<N> d, s;
    d.left = 77;
    d.right = 99;
    for (int i = 0; i < N; ++i) s.bytes.data[i] = i + k;
    int result = copy(&d.bytes, &s.bytes, k);
    for (int i = 0; i < N; ++i) if (d.bytes.data[i] != (unsigned char)(i + k)) return false;
    return result == 5 * k && d.left == 77 && d.right == 99;
}
int main(int argc, char **) {
    int k = argc & 1;
    return !(ok<3>(k) && ok<7>(k) && ok<15>(k) && ok<19>(k) && ok<31>(k) && ok<33>(k) &&
             ok<127>(k) && ok<128>(k) && ok<129>(k) && ok<159>(k) && ok<512>(k));
}
""")
    check(compiler, work, ["copy.cpp"], 1, "")


def test_vector_pairs(compiler, work):
    # Unrolling exposes adjacent 128-bit reads and repeated stores.
    (work / "pairs.c").write_text("""
__attribute__((noinline)) void sum(float *restrict d, const float *restrict s) {
    for (int i = 0; i < 32; ++i) d[i] = s[i] + s[i+4];
}
__attribute__((noinline)) void fill(float *restrict d, const float *restrict s) {
    for (int i = 0; i < 32; ++i) d[i] = s[2];
}
int main(int argc, char **argv) {
    float a[36], b[32];
    for (int i = 0; i < 36; ++i) a[i] = i + argc;
    sum(b, a);
    for (int i = 0; i < 32; ++i) if (b[i] != 2*i + 6) return 1;
    fill(b, a);
    for (int i = 0; i < 32; ++i) if (b[i] != 3) return 2;
    return 0;
}
""")
    check(compiler, work, ["pairs.c"], 1, "")


def test_libc_replacements(compiler, work):
    # The caller can be cached before a replacement exists. Inlining
    # strnlen or inferring that it has no side effects would lose this call.
    (work / "options.cpp").write_text(r"""
#include <getopt.h>
#include <string.h>
int main(int argc, char **argv) {
    if (optind || getopt_long(argc, argv, "", nullptr, nullptr) != 42) return 1;
    return strnlen("abc", 42) != 23 || optind != 7;
}
""")
    body = r"""
#include <getopt.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
int optind = 0;
int getopt_long(int argc, char *const *argv, const char *spec, const struct option *opts, int *index) {
    return 42;
}
size_t strnlen(const char *s, size_t n) { optind = 7; return 23; }
#ifdef __cplusplus
}
#endif
"""
    for impl in ("options_impl.cpp", "options_impl.c"):
        (work / impl).write_text(body)
        sources = ["options.cpp", impl]
        check(compiler, work, sources, 2 if impl.endswith(".cpp") else 1, "")
        check(compiler, work, sources[::-1], 0, "")
    # The runtime in options.o must not prevent archive extraction.
    subprocess.run([compiler, "--separate", "-O3", "-c", *sources], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "liboptions.a", "options_impl.o"], cwd=work, check=True)
    check(compiler, work, ["options.o", "liboptions.a"], 0, "")
    # No function reference to pull this archive member in.
    (work / "reader.c").write_text("#include <getopt.h>\nint main(void) { return optind != 42; }")
    (work / "initial.c").write_text("#include <getopt.h>\nint optind = 42;")
    subprocess.run([compiler, "--separate", "-O3", "-c", "reader.c", "initial.c"], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "libinitial.a", "initial.o"], cwd=work, check=True)
    check(compiler, work, ["reader.o", "libinitial.a"], 0, "")

    (work / "own.c").write_text(r"""
#include <string.h>
volatile int seen;
size_t strlen(const char *s) { seen = 41; return 0; }
int main(void) { strlen("abc"); return seen != 41; }
""")
    check(compiler, work, ["own.c"], 1, "")
    check(compiler, work, ["own.c"], 0, "")
    (work / "test").unlink()
    check(compiler, work, ["own.c"], 1, "")
    (work / "formats.cpp").write_text(r"""
#include <cstdio>
int main(int argc, char **argv) {
    int n = 0;
    return std::scanf(argv[0], &n) != 5 || std::printf(argv[0], n) != 42;
}
""")
    (work / "formats_impl.c").write_text(r"""
#include <stdio.h>
int printf(const char *s, ...) { return 42; }
int scanf(const char *s, ...) { return 5; }
""")
    formats = ["formats.cpp", "formats_impl.c"]
    check(compiler, work, formats, 2, "")


def test_allocation_replacements(compiler, work):
    # No declarations of the replacements are visible in the caller.
    # The array default must delegate to the replaceable scalar operator.
    (work / "allocate.cpp").write_text("""
#include <cstdio>
int calls, drops;
int* volatile saved;
int main() {
    int* p = new int(42);
    saved = p;
    delete p;
    saved = new int[2]{3, 5};
    int n = saved[1];
    delete[] saved;
    std::printf("%d %d %d", calls, drops, n);
}
""")
    (work / "operators.cpp").write_text("""
#include <cstdlib>
extern int calls, drops;
void* operator new(unsigned long n) { ++calls; return std::malloc(n); }
void operator delete(void* p) noexcept { ++drops; std::free(p); }
""")
    sources = ["allocate.cpp", "operators.cpp"]
    check(compiler, work, sources, 2, "2 2 5")
    check(compiler, work, sources[::-1], 0, "2 2 5")
    subprocess.run([compiler, "--separate", "-O3", "-c", *sources], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "libops.a", "operators.o"], cwd=work, check=True)
    check(compiler, work, ["allocate.o"], 0, "0 0 5")
    check(compiler, work, ["allocate.o", "libops.a"], 0, "2 2 5")

    # A constructor may throw even when allocation uses std::nothrow.
    # Cleanup must use the matching tagged delete in the other unit.
    (work / "allocate.cpp").write_text("""
#include <new>
#include <cstdio>
int calls, drops;
struct Throws { Throws() { throw 7; } };
struct alignas(64) Aligned { Aligned() { throw 9; } };
int main() {
    try { (void)new(std::nothrow) Throws; }
    catch (int n) { std::printf("%d %d %d", calls, drops, n); }
    try { (void)new(std::nothrow) Aligned; }
    catch (int n) { std::printf(" %d %d %d", calls, drops, n); }
    volatile long count = 1L << 62;
    if (new(std::nothrow) int[count]) return 1;
}
""")
    (work / "operators.cpp").write_text("""
#include <new>
#include <cstdlib>
extern int calls, drops;
void* operator new(unsigned long n, const std::nothrow_t&) noexcept { ++calls; return std::malloc(n); }
void operator delete(void* p, const std::nothrow_t&) noexcept { ++drops; std::free(p); }
void* operator new(unsigned long n, std::align_val_t a, const std::nothrow_t&) noexcept {
    calls += 2;
    return std::aligned_alloc((unsigned long)a, n);
}
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept { drops += 2; std::free(p); }
""")
    check(compiler, work, sources, 2, "1 1 7 3 3 9")


def test_library_allocator(compiler, work):
    # No private FTLC block may reach the replacement free. The caller
    # checks ownership itself so only allocator symbols pull in the archive.
    (work / "client.cpp").write_text("""
#include <cstdio>
#include <cstdlib>
#include <list>
#include <vector>
alignas(64) unsigned char pool[65536];
int foreign;
int* watcher;
int owned(void* p) { return (unsigned long)p - (unsigned long)pool < sizeof(pool); }
__attribute__((noinline)) int grow(int* p, std::vector<double>& v) {
    int before = *p;
    v.push_back(173);
    return *p - before;
}
int main() {
    int node, block;
    {
        std::list<int> values;
        values.push_back(42);
        node = owned(&values.front());
        int* p = (int*)std::calloc(4, sizeof(int));
        if (p && p[3]) return 1;
        block = owned(p);
        std::free(p);
        // A request beyond the heap's alignment may fail, but a successful
        // result must still belong to the allocator that receives free.
        void* wide = std::aligned_alloc(64, 64);
        if (wide && ((unsigned long)wide & 63)) return 3;
        std::free(wide);
    }
    // The allocator can modify data unrelated to the vector header.
    int value = 9;
    std::vector<double> v;
    watcher = &value;
    int changed = grow(&value, v);
    watcher = nullptr;
    if (changed != value - 9) return 2;
    std::printf("%d %d %d %d", node, block, foreign, changed);
}
""")
    (work / "heap.cpp").write_text("""
#include <cstdlib>
extern unsigned char pool[65536];
extern int foreign;
extern int* watcher;
int owned(void*);
extern "C" {
void* take(size_t n) {
    static size_t pos = 16;
    if (n > sizeof(pool) - pos) return nullptr;
    if (watcher) ++*watcher;
    void* p = pool + pos;
    pos += (n + 63) & ~63UL;
    return p;
}
void* malloc(size_t) __attribute__((alias("take")));
void free(void* p) { if (p && !owned(p)) ++foreign; }
}
""")
    sources = ["client.cpp", "heap.cpp"]
    check(compiler, work, sources, 2, "1 1 0 1")
    check(compiler, work, sources[::-1], 0, "1 1 0 1")
    subprocess.run([compiler, "--separate", "-O3", "-c", *sources], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "libheap.a", "heap.o"], cwd=work, check=True)
    check(compiler, work, ["client.o"], 0, "0 0 0 0")
    check(compiler, work, ["client.o", "libheap.a"], 0, "1 1 0 1")
    (work / "own_calloc.c").write_text("#include <stdlib.h>\nvoid* calloc(size_t n, size_t m) { return 0; }")
    check(compiler, work, [*sources, "own_calloc.c"], 1, "1 0 0 1")


def test_vector_alignment(compiler, work):
    # Three 64-byte elements require different allocators. In particular a
    # power-of-two stride does not imply the same alignment requirement.
    (work / "storage.cpp").write_text("""
#include <cstdlib>
alignas(64) static unsigned char pool[64][2112];
static unsigned used;
extern "C" void* malloc(size_t n) {
    return n <= 2048 && used < 64 ? pool[used++] + 16 : nullptr;
}
extern "C" void* aligned_alloc(size_t al, size_t n) {
    if (n > 2048 || al > 64 || used == 64) return nullptr;
    return pool[used++] + (al == 32 ? 32 : 0);
}
extern "C" void free(void*) {}
""")
    (work / "vectors.cpp").write_text("""
#include <vector>
struct Plain { long a[8]; };
struct alignas(32) Half { long a[8]; };
struct alignas(64) Full { long a[8]; };
__attribute__((noinline)) int offset(const void* p) { return (unsigned long)p % 64; }
template<class T> bool test(int expected) {
    std::vector<T> v;
    v.reserve(1);
    if (offset(v.data()) != expected) return false;
    v.push_back({{42}});
    v.resize(32);
    if (offset(v.data()) != expected) return false;
    std::vector<std::vector<T>> nested;
    nested.push_back(v);
    auto copy = nested;
    return offset(copy[0].data()) == expected && copy[0][0].a[0] == 42 && copy[0][31].a[0] == 0;
}
int main() { return !(test<Plain>(16) && test<Half>(32) && test<Full>(0)); }
""")
    check(compiler, work, ["vectors.cpp", "storage.cpp"], 2, "")
    check(compiler, work, ["storage.cpp", "vectors.cpp"], 0, "")


def test_container_deallocation(compiler, work):
    # A pointer to a private node still associates the user's namespace
    # through its template arguments. Only the explicit call should use ADL.
    (work / "release.cpp").write_text("""
#include <algorithm>
#include <cstdlib>
#include <deque>
#include <unordered_map>
#include <vector>
namespace app {
struct Key { int n = 0; ~Key() {} };
int calls;
template<class T> void free(T* p) { ++calls; std::free(static_cast<void*>(p)); }
}
int main() {
    {
        std::unordered_map<app::Key*, int> m;
        m.reserve(64);
        std::deque<app::Key> d;
        d.emplace_back();
        std::vector<app::Key> v;
        v.resize(3);
        v.resize(32);
        std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.n < b.n; });
    }
    free(static_cast<app::Key*>(nullptr));
    return app::calls != 1;
}
""")
    check(compiler, work, ["release.cpp"], 1, "")


def test_neon(compiler, work):
    # Exercise high bytes, unaligned data, wrapping versus widening sums,
    # and a vector that must remain live past the first store.
    source = r"""
#include <arm_neon.h>
__attribute__((noinline)) int adjust(uint8_t *p, int k) {
    uint8x16_t a = vld1q_u8(p);
    uint8x16_t b = vaddq_u8(a, vdupq_n_u8(k));
    vst1q_u8(p, b);
    uint8x16_t mask = vceqq_u8(b, vdupq_n_u8(0));
    return vaddlvq_u8(b) == 2047 && vaddvq_u8(b) == 255 &&
           vaddlvq_u8(vcntq_u8(mask)) == 8 && vgetq_lane_u8(a, 15) == 254;
}
int main(int argc, char **argv) {
    uint8_t bytes[18] = {77, 255, 254, 0, 254, 0, 254, 0, 254, 0, 254, 0, 254, 0, 254, 0, 254, 88};
    int k = argc;
    if (!adjust(bytes + 1, k) || bytes[0] != 77 || bytes[1] || bytes[16] != 255 || bytes[17] != 88) return 1;
    int16x8_t s = vmulq_s16(vdupq_n_s16(-300), vdupq_n_s16(k + 1));
    if (vaddlvq_s16(s) != -4800) return 2;
    uint64x2_t t = vdupq_n_u64((1ul << 40) + k);
    if (vaddvq_u64(t) != (2ul << 40) + 2) return 3;
    float x[4] = {2, 4, 6, 8};
    vst1q_f32(x, vmulq_f32(vld1q_f32(x), vdupq_n_f32(0.5f * k)));
    double y[2] = {3, 5};
    vst1q_f64(y, vaddq_f64(vld1q_f64(y), vdupq_n_f64(k)));
    return x[0] != 1 || x[3] != 4 || y[0] != 4 || y[1] != 6;
}
"""
    for name in ("lanes.c", "lanes.cpp"):
        (work / name).write_text(source)
        check(compiler, work, [name], 1, "")
        subprocess.run([compiler, "-O0", "-w", name, "-o", "debug"], cwd=work, check=True)
        subprocess.run([work / "debug"], cwd=work, check=True)
