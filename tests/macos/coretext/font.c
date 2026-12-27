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
