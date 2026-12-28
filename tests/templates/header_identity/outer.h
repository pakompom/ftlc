#pragma once
#include "tag.h"

// First used from the second file, so the shared body must still see
// the unnamed namespace from the file in which it was defined.
struct Reader {
    static int read(double v) { return convert<int>(v); }
};
