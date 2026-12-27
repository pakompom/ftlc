struct R { int right; };
struct Factory { virtual R* get(bool) = 0; virtual R& ref() = 0; };
struct Other { virtual R* get(bool) = 0; };
bool check(Factory*, Other*, R*);
