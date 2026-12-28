#include "types.h"

int wire::decode(Packet *p) { return p->value; }
int wire::decode(Mode mode) { return mode; }
int decode(Packet *p) { return -p->value; }
