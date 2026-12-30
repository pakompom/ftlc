#include <errno.h>
#include <stdio.h>
#include <fcntl.h>
#include <sys/stat.h>
_Static_assert(S_IREAD == S_IRUSR && S_IWRITE == S_IWUSR && S_IEXEC == S_IXUSR, "Darwin owner mode aliases");
_Static_assert(sizeof(struct stat64) == sizeof(struct stat), "stat64 forwards its buffer to stat");
int main(void) {
    struct stat before;
    struct stat64 after;
    if (renamex_np("a", "b", RENAME_EXCL) != -1 || errno != EEXIST) return 1;
    return stat("a", &before) || renameatx_np(AT_FDCWD, "a", AT_FDCWD, "c", RENAME_EXCL)
        || stat64("c", &after) || before.st_birthtime != after.st_birthtime;
}
