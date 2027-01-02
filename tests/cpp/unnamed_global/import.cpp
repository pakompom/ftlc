#include <string>

namespace { int to_string(int) { return 0; } }
using std::to_string;

// The using-declaration wins in this translation unit only.
bool direct_import() { return ::to_string(3) == "3"; }
