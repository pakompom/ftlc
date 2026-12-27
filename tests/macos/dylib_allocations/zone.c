#include <malloc/malloc.h>
static malloc_zone_t *zone;
static unsigned before;
unsigned count(void) {
    malloc_statistics_t stats;
    malloc_zone_statistics(zone, &stats);
    return stats.blocks_in_use;
}
char *allocate(void) {
    zone = malloc_create_zone(0, 0);
    before = count();
    return malloc_zone_malloc(zone, 32);
}
int live(void) { return count() > before; }
int released(void) {
    int ok = count() == before;
    malloc_destroy_zone(zone);
    return ok;
}
