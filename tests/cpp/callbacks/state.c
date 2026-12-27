#include "state.h"
_Thread_local int state = 7;
int local(void) { return state + STEP; }
int (*read_state)(void) = local;
