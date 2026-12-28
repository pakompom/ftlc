struct Holder {
    typedef struct Row { int x; } Row;
};
typedef struct Row { int y; } Row;

int read(Holder::Row r) { return r.x; }
int read(Row r) { return r.y + 1; }

typedef unsigned char Byte;
void paint(Byte(colors)[2][3]) { colors[1][2] = 9; }
int pixel(Byte(value)) noexcept { return value; }

int main() {
    Byte a[2][3] = {};
    paint(a);
    return pixel(a[1][2]) != 9 || read(Holder::Row{3}) != 3 || read(Row{3}) != 4;
}
