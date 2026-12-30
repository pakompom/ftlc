#include <mach/host_info.h>
#include <mach/mach.h>
#include <objc/runtime.h>
#include <_types/_uint64_t.h>
#include <stdint.h>
#include <sys/types.h>

struct Counter { static int read(int64_t, uint64_t, u_int64_t); };

int main() {
    task_id_token_t token = MACH_PORT_NULL;
    vm_size_t size;
    if (host_page_size(mach_host_self(), &size) || *&vm_page_size != size) return 2;
    return !Counter::read(-1, UINT64_C(1) << 50, token + 7);
}
