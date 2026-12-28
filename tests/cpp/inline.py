from separate_support import Program


test_shared_init = Program("other.cpp", "main.cpp")
test_inline_declarations = Program("-O0", "other.cpp", "main.cpp")
