// An otherwise stateless header function can be used as an identity.
#include "callback.h"
int first() { return call<get>() + invoke(tick); }
