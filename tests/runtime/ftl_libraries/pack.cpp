#include <ftl/compress.h>

bool roundtrip(const std::string& text) {
    using namespace ftl::compress;
    auto a = gunzip(gzip(text));
    auto b = unzstd(zstd(text));
    return a && b && *a == text && *b == text;
}
