int slots[] = {10, 20, 30};
int read_slot(int i) { return slots[i]; }
int (*address(void))(int) { return read_slot; }
int *last(void) { return slots+2; }
