namespace api {
struct Client { int n; };
extern "C" Client* read_handle(int) __asm__("fetch");
extern int n __asm__("counter");
}
int read(api::Client* p) { return p->n; }
int read(void*) { return -1; }
int main() {
    auto f = &api::read_handle;
    return read(api::read_handle(api::n)) != 16 || read(f(10)) != 17;
}
