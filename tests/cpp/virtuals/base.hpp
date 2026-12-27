struct Base { virtual int get() = 0; virtual ~Base() {} };
struct Other { virtual int times(int) = 0; };
Base *make();
