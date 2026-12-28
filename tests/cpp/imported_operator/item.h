#pragma once
// Different macro values make the front end replay this overload set.
struct Item { int x; };
inline bool operator==(Item a, Item b) { return a.x == b.x; }
struct Local {};
static bool operator==(Local, Local) { static int calls; return ++calls == 1; }
namespace other {
    struct Tag {};
    inline bool operator==(Tag, Tag) { return true; }
}
using other::operator==;
#ifdef FIRST
int first();
#endif
