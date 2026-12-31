#include <spawn.h>
#include <sys/wait.h>

#include <sys/ioctl.h>
#include <poll.h>
#include <signal.h>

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
    if (dir.size()) {
#if defined(__APPLE__) && !defined(__FTLC__) && __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ >= 260000
        e = posix_spawn_file_actions_addchdir(&actions, dir.data());
#else
        e = posix_spawn_file_actions_addchdir_np(&actions, dir.data());
#endif
    }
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

PS_RTL bool ps_pipe(int& reader, int& writer) {
    int fd[2];
#if defined(__APPLE__) && !defined(__FTLC__)
    if (pipe(fd) < 0) return false;
    if (fcntl(fd[0], F_SETFD, FD_CLOEXEC) < 0 || fcntl(fd[1], F_SETFD, FD_CLOEXEC) < 0) {
        close(fd[0]); close(fd[1]);
        return false;
    }
#else
    if (pipe2(fd, O_CLOEXEC) < 0) return false;
#endif
    // Keep both ends out of the range overwritten by child redirections.
    for (int i = 0; i < 2; ++i) if (fd[i] <= 2) {
        int copy = fcntl(fd[i], F_DUPFD_CLOEXEC, 3);
        close(fd[i]);
        if (copy < 0) { close(fd[1-i]); return false; }
        fd[i] = copy;
    }
    reader = fd[0];
    writer = fd[1];
    return true;
}

PS_RTL int ps_pipe_available(int fd) {
    int n = 0;
    return ioctl(fd, FIONREAD, &n) < 0 ? 0 : n;
}

PS_RTL int ps_pipe_poll(int output, int error, int timeout) {
    struct pollfd fds[2] = {{output, POLLIN, 0}, {error, POLLIN, 0}};
    int rc = poll(fds, 2, timeout);
    if (rc < 0) return errno == EINTR ? 0 : -1;
    return (fds[0].revents ? 1 : 0) | (fds[1].revents ? 2 : 0);
}

PS_RTL bool ps_signal_process(int pid, int signal) { return kill(pid, signal) == 0; }

PS_LOCAL void* ps_reap_child(void* handle) {
    int status;
    ps_wait_process(int(intptr_t(handle)), status, true);
    return nullptr;
}

PS_RTL void ps_detach_process(int pid) {
    pthread_t thread;
    if (!pthread_create(&thread, nullptr, ps_reap_child, (void*)intptr_t(pid)))
        pthread_detach(thread);
}
