#include "table.h"
struct Record { int x; };
Table::Table() {}
Table* identity(Table*);
extern "C" int width();
int main() {
    Table t;
    return sizeof(*identity(&t)->slots.p) != width();
}
