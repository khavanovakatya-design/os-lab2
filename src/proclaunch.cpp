#include "proclaunch.h"

#ifdef _WIN32

#include <windows.h>
#include <string>
#include <vector>
#include <cstring>

static void append_arg(std::string &cmd, const char *arg) {
    bool need_quotes = (*arg == '\0') || std::strpbrk(arg, " \t\n\v\"") != nullptr;
    if (!need_quotes) { cmd += arg; return; }

    cmd += '"';
    for (const char *p = arg; ; ++p) {
        size_t backslashes = 0;
        while (*p == '\\') { ++backslashes; ++p; }

        if (*p == '\0') {
            cmd.append(backslashes * 2, '\\');
            break;
        } else if (*p == '"') {
            cmd.append(backslashes * 2 + 1, '\\');
            cmd += '"';
        } else {
            cmd.append(backslashes, '\\');
            cmd += *p;
        }
    }
    cmd += '"';
}

int pl_start(const char *const argv[], pl_process *proc) {
    if (!argv || !argv[0] || !proc) return -1;

    std::string cmd;
    for (int i = 0; argv[i]; ++i) {
        if (i) cmd += ' ';
        append_arg(cmd, argv[i]);
    }
    std::vector<char> buf(cmd.begin(), cmd.end());
    buf.push_back('\0');

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;

    if (!CreateProcessA(NULL, buf.data(), NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
        return -1;

    CloseHandle(pi.hThread);
    proc->handle = (intptr_t)pi.hProcess;
    proc->pid = (long)pi.dwProcessId;
    return 0;
}

int pl_wait(pl_process *proc, int *exit_code) {
    if (!proc || !proc->handle || !exit_code) return -1;
    HANDLE h = (HANDLE)proc->handle;

    if (WaitForSingleObject(h, INFINITE) != WAIT_OBJECT_0) return -1;

    DWORD code;
    if (!GetExitCodeProcess(h, &code)) return -1;
    CloseHandle(h);
    proc->handle = 0;
    *exit_code = (int)code;
    return 0;
}

int pl_poll(pl_process *proc, int *exit_code) {
    if (!proc || !proc->handle || !exit_code) return -1;
    HANDLE h = (HANDLE)proc->handle;

    DWORD r = WaitForSingleObject(h, 0);
    if (r == WAIT_TIMEOUT) return 0;
    if (r != WAIT_OBJECT_0) return -1;

    DWORD code;
    if (!GetExitCodeProcess(h, &code)) return -1;
    CloseHandle(h);
    proc->handle = 0;
    *exit_code = (int)code;
    return 1;
}

#else

#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <errno.h>

static int status_to_code(int status) {
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return -1;
}

int pl_start(const char *const argv[], pl_process *proc) {
    if (!argv || !argv[0] || !proc) return -1;

    int fds[2];
    if (pipe(fds) != 0) return -1;

    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    fcntl(fds[1], F_SETFD, FD_CLOEXEC);

    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }

    if (pid == 0) {
        execvp(argv[0], (char *const *)argv);

        int err = errno;
        ssize_t w = write(fds[1], &err, sizeof err);
        (void)w;

        _exit(127);
    }

    close(fds[1]);

    int err = 0;
    ssize_t n;
    do {
        n = read(fds[0], &err, sizeof err);
    } while (n < 0 && errno == EINTR);
    close(fds[0]);

    if (n > 0) {
        int st;
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {
        }
        return -1;
    }

    proc->pid = (long)pid;
    proc->handle = 0;
    return 0;
}

int pl_wait(pl_process *proc, int *exit_code) {
    if (!proc || proc->pid <= 0 || !exit_code) return -1;

    int status;
    pid_t r;
    do {
        r = waitpid((pid_t)proc->pid, &status, 0);
    } while (r < 0 && errno == EINTR);
    if (r < 0) return -1;

    proc->pid = 0;
    *exit_code = status_to_code(status);
    return 0;
}

int pl_poll(pl_process *proc, int *exit_code) {
    if (!proc || proc->pid <= 0 || !exit_code) return -1;

    int status;
    pid_t r;
    do {
        r = waitpid((pid_t)proc->pid, &status, WNOHANG);
    } while (r < 0 && errno == EINTR);

    if (r < 0) return -1;

    if (r == 0) return 0;

    proc->pid = 0;
    *exit_code = status_to_code(status);
    return 1;
}

#endif