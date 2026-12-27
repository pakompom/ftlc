#include <CoreGraphics/CGPath.h>
void callback(const CGPathElement*) {}
void submit(CGPathRef path) { CGPathApplyWithBlock(path, callback); }
