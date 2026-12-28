#include <stdint.h>
#include <sys/types.h>

struct Counter { static int read(int64_t, uint64_t, u_int64_t); };

// The SDK's type fragments must not change the member signature.
#include <mach/host_info.h>
#include <_types/_uint64_t.h>

int Counter::read(int64_t s, uint64_t u, u_int64_t b) {
    return s == -1 && u == UINT64_C(1) << 50 && b == 7;
}
