#pragma once
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <json.hpp>
#include <mutex>
#include <regex>
#include <set>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <cmath>
#include <map>
#include <sstream>
#include <vector>
#ifdef _WIN32
#include <shlobj.h>
#include <windows.h>
#endif

namespace fs = std::filesystem;
using namespace std;
using json = nlohmann::json;
using Path = fs::path;
using Args = vector<string>;
inline Path appDir;
inline bool portable = false;
inline void checkCancel();
#ifdef _WIN32
inline volatile LONG cancelled = 0;
inline BOOL WINAPI interrupt(DWORD type) {
    if (type != CTRL_C_EVENT && type != CTRL_BREAK_EVENT)
        return FALSE;
    InterlockedExchange(&cancelled, 1);
    return TRUE;
}
inline auto processId() {
    return GetCurrentProcessId();
}
#else
#include "posix.hpp"
inline auto processId() {
    return getpid();
}
#endif
inline void checkCancel() {
    if (cancelled)
        throw runtime_error("Cancelled");
}
inline Path userDirectory(bool roaming = false) {
    if (portable)
        return appDir / "Portable";
#ifdef _WIN32
    wchar_t buffer[32768];
    DWORD size = GetEnvironmentVariableW(roaming ? L"APPDATA" : L"LOCALAPPDATA", buffer, 32768);
    if (!size || size >= 32768 || !Path(buffer).is_absolute())
        throw runtime_error("Cannot locate AppData. Try --portable.");
    return Path(buffer) / "StreamMii";
#else
    return profileDirectory(roaming);
#endif
}
inline mutex consoleMutex;
inline void logLine(const string &line) {
    lock_guard<mutex> lock(consoleMutex);
    cout << line << endl;
}
#ifdef _WIN32
inline Path executable(string name) {
    Path p = fs::u8path(name);
    if (p.has_parent_path())
        return fs::absolute(p);
    if (!p.has_extension())
        p += ".exe";
    if (fs::is_regular_file(appDir / p))
        return appDir / p;
    wchar_t paths[32768] = {};
    DWORD len = GetEnvironmentVariableW(L"PATH", paths, 32768);
    if (len && len < 32768) {
        wistringstream dirs(paths);
        wstring dir;
        while (getline(dirs, dir, L';')) {
            dir.erase(remove(dir.begin(), dir.end(), L'"'), dir.end());
            if (Path(dir).is_absolute() && fs::is_regular_file(Path(dir) / p))
                return Path(dir) / p;
        }
    }
    throw runtime_error("Cannot find " + name + " beside StreamMii or on PATH");
}
struct Handle {
    Handle() = default;
    explicit Handle(HANDLE value) : h(value) {}
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    HANDLE h = nullptr;
    ~Handle() { close(); }
    void close() {
        if (h && h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
        h = nullptr;
    }
};
// Quote a single Windows argv entry, including backslashes before the closing quote.
inline wstring quoteArg(const wstring &s) {
    wstring q = L"\"";
    size_t slashes = 0;
    for (auto c : s) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        q.append(c == L'"' ? 2 * slashes + 1 : slashes, L'\\');
        slashes = 0;
        q += c;
    }
    return q + wstring(2 * slashes, L'\\') + L"\"";
}
inline string run(const string &tool, const Args &args, double timeout = 0,
                  const function<void(const char *, size_t)> &consume = {}) {
    checkCancel();
    Path exe = executable(tool);
    wstring command = quoteArg(exe.native());
    for (auto &arg : args)
        command += L" " + quoteArg(fs::u8path(arg).native());
    // A verbose FFprobe result can fill the default 4 KB pipe while we wait
    // for the process. Keep the usual multi-track JSON in one buffer.
    constexpr DWORD pipeSize = 64 * 1024;
    // Do not pass another pending launch's inheritable writer to this child.
    static mutex launchMutex;
    unique_lock<mutex> launching(launchMutex);
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    Handle reader, writer;
    if (!CreatePipe(&reader.h, &writer.h, &sa, pipeSize) ||
        !SetHandleInformation(reader.h, HANDLE_FLAG_INHERIT, 0))
        throw runtime_error("Cannot create pipe");
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = writer.h;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE,
                        CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si, &pi))
        throw runtime_error("Cannot start " + tool + " (Windows error " +
                            to_string(GetLastError()) + ")");
    Handle proc{pi.hProcess}, thread{pi.hThread};
    writer.close();
    launching.unlock();
    auto start = GetTickCount64();
    string out;
    try {
        for (;;) {
            checkCancel();
            if (timeout > 0 && GetTickCount64() - start > timeout * 1000)
                throw runtime_error(tool + " timed out");
            DWORD avail = 0, n = 0;
            char buf[8192];
            if (PeekNamedPipe(reader.h, nullptr, 0, nullptr, &avail, nullptr) && avail) {
                if (!ReadFile(reader.h, buf, min<DWORD>(sizeof(buf), avail), &n, nullptr))
                    throw runtime_error("Pipe read failed");
                if (consume)
                    consume(buf, n);
                else
                    out.append(buf, n);
                continue;
            }
            if (WaitForSingleObject(proc.h, 15) == WAIT_OBJECT_0) {
                if (!PeekNamedPipe(reader.h, nullptr, 0, nullptr, &avail, nullptr) || !avail)
                    break;
            }
        }
    } catch (...) {
        TerminateProcess(proc.h, 1);
        WaitForSingleObject(proc.h, INFINITE);
        throw;
    }
    DWORD code = 1;
    GetExitCodeProcess(proc.h, &code);
    if (code)
        throw runtime_error(tool + " exited with " + to_string(code));
    return out;
}
#endif
