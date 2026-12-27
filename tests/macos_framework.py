import subprocess


def test_coretext(compiler, work):
    # Exercise a data import (kCTFontURLAttribute) and pass a URL from
    # CoreText to CoreFoundation without touching a window or the font file.
    code = """
#include <CoreText/CoreText.h>
int main(void) {
    CFStringRef name = CFStringCreateWithCString(0, "Helvetica", kCFStringEncodingUTF8);
    CTFontRef font = CTFontCreateWithName(name, 12, 0);
    if (!font || CTFontGetSize(font) != 12) return 1;
    CFTypeRef url = CTFontCopyAttribute(font, kCTFontURLAttribute);
    if (!url || CFGetTypeID(url) != CFURLGetTypeID()) return 2;
    CFStringRef path = CFURLCopyFileSystemPath((CFURLRef)url, kCFURLPOSIXPathStyle);
    if (!path || CFStringGetLength(path) < 2) return 3;
    CFRelease(path);
    CFRelease(url);
    CFRelease(font);
    CFRelease(name);
    return 0;
}
"""
    for source in ("font.c", "font.cpp"):
        (work / source).write_text(code)
        subprocess.run([compiler, "--separate", "-w", "-O2", source, "-framework", "CoreText",
                        "-framework", "CoreFoundation", "-o", "font"], cwd=work, check=True)
        subprocess.run(["./font"], cwd=work, check=True)

    (work / "block.cpp").write_text("""
#include <CoreGraphics/CGPath.h>
void callback(const CGPathElement*) {}
void submit(CGPathRef path) { CGPathApplyWithBlock(path, callback); }
""")
    result = subprocess.run([compiler, "--separate", "-w", "-c", "block.cpp"],
                            cwd=work, text=True, capture_output=True)
    assert result.returncode and "Darwin block" in result.stderr, result.stderr


def test_dylib_allocations(compiler, work):
    # A private malloc zone lets us verify that free released the storage
    # without examining a dangling pointer or relying on address reuse.
    (work / "zone.c").write_text("""
#include <malloc/malloc.h>
static malloc_zone_t *zone;
static unsigned before;
unsigned count(void) {
    malloc_statistics_t stats;
    malloc_zone_statistics(zone, &stats);
    return stats.blocks_in_use;
}
char *allocate(void) {
    zone = malloc_create_zone(0, 0);
    before = count();
    return malloc_zone_malloc(zone, 32);
}
int live(void) { return count() > before; }
int released(void) {
    int ok = count() == before;
    malloc_destroy_zone(zone);
    return ok;
}
""")
    (work / "heaps.c").write_text("""
#include <libxml/parser.h>
#include <malloc/malloc.h>
#include <stdlib.h>
#include <string.h>
char *allocate(void);
int live(void), released(void);
int main(void) {
    char *p = allocate();
    if (!p || !live() || malloc_size(p) < 32) return 1;
    p[23] = 42;
    p = realloc(p, 16384);
    if (!p || !live() || malloc_size(p) < 16384 || p[23] != 42) return 2;
    free(p);
    if (!released()) return 3;

    // Recent Apple SDKs expand xmlFree into a direct call to free.
    xmlChar *text = xmlStrdup((const xmlChar*)"abcdef");
    if (!text) return 4;
    text = realloc(text, 2048);
    if (!text || strcmp((const char*)text, "abcdef")) return 5;
    xmlFree(text);
    return 0;
}
""")
    sdk = subprocess.check_output(["xcrun", "--show-sdk-path"], text=True).strip()
    subprocess.run(["clang", "-dynamiclib", "zone.c", "-o", work / "libzone.dylib"], cwd=work, check=True)
    subprocess.run([compiler, "--separate", "-O3", "-I" + sdk + "/usr/include/libxml2", "heaps.c",
                    "-L.", "-lzone", "-lxml2", "-o", "heaps"], cwd=work, check=True)
    subprocess.run(["./heaps"], cwd=work, check=True)
