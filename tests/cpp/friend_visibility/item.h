#if defined(SECOND) && defined(FORWARD)
struct Item;
#else
struct Item { friend inline int scale(int); };
#endif
int scale(int x) { return x * 2; }
