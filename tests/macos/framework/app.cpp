#include <Point/Point.h>
#include <OpenGL/gl3.h>
#include <zlib.h>
static auto volatile query = &glGetString;
int main() {
    return !query || point(7) != 42 || crc32(0, (const Bytef*)"123456789", 9) != 0xcbf43926UL;
}
