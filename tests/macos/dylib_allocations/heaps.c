#include <libxml/parser.h>
#include <malloc/malloc.h>
#include <stdlib.h>
#include <string.h>
char *allocate(void);
int live(void), released(void);
int main(void) {
    char *p = allocate();
    if (!p || !live() || malloc_size(p) < 32) return 1;
    p[23] = 42;
    p = realloc(p, 16384);
    if (!p || !live() || malloc_size(p) < 16384 || p[23] != 42) return 2;
    free(p);
    if (!released()) return 3;

    // Recent Apple SDKs expand xmlFree into a direct call to free.
    xmlChar *text = xmlStrdup((const xmlChar*)"abcdef");
    if (!text) return 4;
    text = realloc(text, 2048);
    if (!text || strcmp((const char*)text, "abcdef")) return 5;
    xmlFree(text);
    return 0;
}
