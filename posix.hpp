#pragma once
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

inline volatile sig_atomic_t cancelled = 0;
inline void interrupt(int) {
    cancelled = 1;
}

inline Path programDirectory() {
#ifdef __APPLE__
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    vector<char> path(size);
    if (_NSGetExecutablePath(path.data(), &size))
        throw runtime_error("Cannot locate executable");
    return fs::canonical(path.data()).parent_path();
#else
    return fs::read_symlink("/proc/self/exe").parent_path();
#endif
}

inline Path homeDirectory() {
    const char *home = getenv("HOME");
    if (!home || !Path(home).is_absolute())
        throw runtime_error("Cannot locate HOME. Try --portable.");
    return home;
}

inline Path profileDirectory(bool config) {
#ifdef __APPLE__
    return homeDirectory() / "Library" / "Application Support" / "StreamMii";
#else
    const char *root = getenv(config ? "XDG_CONFIG_HOME" : "XDG_STATE_HOME");
    if (root && Path(root).is_absolute())
        return Path(root) / "streammii";
    return homeDirectory() / (config ? ".config" : ".local/state") / "streammii";
#endif
}

struct Descriptor {
    int fd = -1;
    Descriptor() = default;
    Descriptor(const Descriptor &) = delete;
    Descriptor &operator=(const Descriptor &) = delete;
    void close() {
        if (fd >= 0)
            ::close(fd);
        fd = -1;
    }
    ~Descriptor() { close(); }
};

inline Path executable(string name) {
    auto usable = [](const Path &p) {
        return fs::is_regular_file(p) && access(p.c_str(), X_OK) == 0;
    };
    if (Path(name).has_parent_path())
        return fs::absolute(name);
    if (usable(appDir / name))
        return appDir / name;
    if (const char *env = getenv("PATH")) {
        istringstream paths(env);
        string dir;
        while (getline(paths, dir, ':'))
            if (Path(dir).is_absolute() && usable(Path(dir) / name))
                return Path(dir) / name;
    }
    throw runtime_error("Cannot find " + name + " beside StreamMii or on PATH");
}

// No shell. Prepare argv before fork so the child only calls async-signal-safe functions.
inline string run(const string &tool, const Args &args, double timeout = 0,
                  const function<void(const char *, size_t)> &consume = {}) {
    checkCancel();
    auto exe = executable(tool).string();
    vector<char *> argv{exe.data()};
    for (auto &arg : args)
        argv.push_back(const_cast<char *>(arg.c_str()));
    argv.push_back(nullptr);
    auto command = argv.data();
    static mutex launchMutex;
    unique_lock<mutex> lock(launchMutex);
    int fds[2];
    if (pipe(fds))
        throw runtime_error("Cannot create pipe");
    Descriptor reader, writer;
    reader.fd = fds[0];
    writer.fd = fds[1];
    if (fcntl(reader.fd, F_SETFD, FD_CLOEXEC) < 0 || fcntl(reader.fd, F_SETFL, O_NONBLOCK) < 0)
        throw runtime_error("Cannot configure pipe");
    pid_t pid = fork();
    if (pid < 0)
        throw runtime_error("Cannot start " + tool);
    if (!pid) {
        ::close(fds[0]);
        if (dup2(fds[1], STDOUT_FILENO) < 0)
            _exit(126);
        if (fds[1] != STDOUT_FILENO)
            ::close(fds[1]);
        execv(command[0], command);
        _exit(127);
    }
    writer.close();
    lock.unlock();
    string result;
    auto start = chrono::steady_clock::now();
    int status = 0;
    bool exited = false;
    try {
        for (;;) {
            checkCancel();
            if (timeout > 0 &&
                chrono::duration<double>(chrono::steady_clock::now() - start).count() > timeout)
                throw runtime_error(tool + " timed out");
            char buf[32768];
            auto n = ::read(reader.fd, buf, sizeof buf);
            if (n > 0) {
                if (consume)
                    consume(buf, size_t(n));
                else
                    result.append(buf, size_t(n));
                continue;
            }
            if (n < 0 && errno == EINTR)
                continue;
            if (n < 0 && errno != EAGAIN)
                throw runtime_error("Pipe read failed");
            if (exited)
                break;
            auto done = waitpid(pid, &status, WNOHANG);
            if (done == pid) {
                exited = true;
                continue;
            }
            if (done < 0 && errno != EINTR)
                throw runtime_error("Cannot wait for " + tool);
            pollfd input{reader.fd, POLLIN, 0};
            if (n == 0)
                poll(nullptr, 0, 1);
            else
                poll(&input, 1, 25);
        }
    } catch (...) {
        if (!exited) {
            kill(pid, SIGKILL);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
            }
        }
        throw;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status))
        throw runtime_error(tool + " failed");
    return result;
}