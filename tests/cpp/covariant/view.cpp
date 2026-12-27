#include "view.h"
bool check(Factory* f, Other* o, R* p) {
    return f->get(true) == p && !f->get(false) && &f->ref() == p && o->get(true) == p;
}
