__attribute__((section("records"))) int a = 42, b = 7;
int *p = &b;

// A local registry still needs its bounds, independently of records.
__attribute__((section("rows"))) static int x = 1, y = 2;
extern int __start_rows[], __stop_rows[];
int rows_ok(void) {
    return __stop_rows - __start_rows == 2 && __start_rows[1] == 2;
}
