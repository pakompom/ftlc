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
