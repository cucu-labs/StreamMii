#pragma once
#include "library.hpp"
#include <thread>
#ifdef _WIN32
#include <winioctl.h>
#elif defined(__linux__)
#include <sys/stat.h>
#include <sys/sysmacros.h>
#endif

inline bool seekPenalty(Path path) {
    if (path.empty())
        return false;
    while (!fs::exists(path) && path.has_relative_path())
        path = path.parent_path();
#ifdef _WIN32
    auto root = path.root_path().native();
    if (GetDriveTypeW(root.c_str()) != DRIVE_FIXED)
        return true;
    Handle disk(CreateFileW((L"\\\\.\\" + path.root_name().native()).c_str(), 0,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
                            nullptr));
    STORAGE_PROPERTY_QUERY query{};
    query.PropertyId = StorageDeviceSeekPenaltyProperty;
    DEVICE_SEEK_PENALTY_DESCRIPTOR info{};
    DWORD bytes = 0;
    return disk.h == INVALID_HANDLE_VALUE ||
           !DeviceIoControl(disk.h, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof query, &info,
                            sizeof info, &bytes, nullptr) ||
           info.IncursSeekPenalty;
#elif defined(__linux__)
    struct stat st{};
    if (stat(path.c_str(), &st))
        return true;
    Path device =
        Path("/sys/dev/block") / (to_string(major(st.st_dev)) + ":" + to_string(minor(st.st_dev)));
    if (fs::exists(device / "partition"))
        device /= "..";
    int spinning = 1;
    ifstream(device / "queue/rotational") >> spinning;
    return spinning != 0;
#else
    return path.string().find("/Volumes/") == 0;
#endif
}
inline unsigned chooseWorkers(const Options &o) {
    if (seekPenalty(o.library))
        return 1;
    for (auto &path : o.inputs)
        if (seekPenalty(fs::absolute(path)))
            return 1;
    unsigned n = clamp(thread::hardware_concurrency() / 4, 1u, 4u);
#ifdef _WIN32
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof(m);
    if (GlobalMemoryStatusEx(&m))
        n = min(n, max(1u, unsigned(m.ullAvailPhys >> 30)));
#elif defined(__linux__)
    long pages = sysconf(_SC_AVPHYS_PAGES), bytes = sysconf(_SC_PAGESIZE);
    if (pages > 0 && bytes > 0)
        n = min(n, max(1u, unsigned((uint64_t(pages) * bytes) >> 30)));
#endif
    return n;
}