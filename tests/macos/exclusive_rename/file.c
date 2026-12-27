#include <errno.h>
#include <stdio.h>
#include <fcntl.h>
#include <sys/stat.h>
_Static_assert(S_IREAD == S_IRUSR && S_IWRITE == S_IWUSR && S_IEXEC == S_IXUSR, "Darwin owner mode aliases");
int main(void) {
    if (renamex_np("a", "b", RENAME_EXCL) != -1 || errno != EEXIST) return 1;
    return renameatx_np(AT_FDCWD, "a", AT_FDCWD, "c", RENAME_EXCL);
}
