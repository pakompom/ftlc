#include <spawn.h>
#include <sys/wait.h>

extern char** environ;

PS_RTL int ps_spawn(const PsStr& path, const PsStr& dir, PsOpen<PsStr> args, bool search,
                    int input, int output, int error) {
    PsDyn<char*> argv;
    argv.resize(args.size() + 2);
    argv[0] = (char*)path.data();
    for (intptr_t i = 0; i < args.size(); ++i) argv[i+1] = (char*)args[i].data();
    argv[args.size()+1] = nullptr;
    posix_spawn_file_actions_t actions;
    int e = posix_spawn_file_actions_init(&actions);
    if (e) return -e;
    if (dir.size()) e = posix_spawn_file_actions_addchdir_np(&actions, dir.data());
    int handles[] = {input, output, error};
    for (int i = 0; i < 3 && !e; ++i)
        if (handles[i] >= 0) e = posix_spawn_file_actions_adddup2(&actions, handles[i], i);
    pid_t pid = 0;
    if (!e) {
        if (search) e = posix_spawnp(&pid, path.data(), &actions, nullptr, argv.data(), environ);
        else e = posix_spawn(&pid, path.data(), &actions, nullptr, argv.data(), environ);
    }
    posix_spawn_file_actions_destroy(&actions);
    return e ? -e : pid;
}

PS_RTL int ps_wait_process(int pid, int& status, bool block) {
    int r;
    do r = waitpid(pid, &status, block ? 0 : WNOHANG); while (r < 0 && errno == EINTR);
    return r;
}
