// Startup must write envp only to the C runtime's environ, even when
// internal variables have the same spelling and pointer-sized storage.
static long environ = 7;
namespace local { long environ = 11; }

int main() {
    return environ != 7 || local::environ != 11;
}
