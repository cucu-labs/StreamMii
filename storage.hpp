#pragma once
#include "library.hpp"
#include <atomic>
inline json stamp(const Path &p) {
    return {{"path", p.u8string()},
            {"size", fs::file_size(p)},
            {"mtime", fs::last_write_time(p).time_since_epoch().count()}};
}
inline json stamps(const vector<Path> &paths) {
    json list = json::array();
    for (auto &p : paths)
        list.push_back(stamp(p));
    return list;
}
inline void saveJson(const Path &path, const json &data) {
    ofstream out;
    out.exceptions(ios::badbit | ios::failbit);
    out.open(path, ios::binary);
    out << data.dump(2, ' ', false, json::error_handler_t::replace) << "\n";
    out.close();
}
inline void ensure(const Path &dir) {
    if (dir.empty() || dir == dir.root_path())
        return;
    ensure(dir.parent_path());
    if (linked(dir))
        throw runtime_error("Refusing junction or symbolic link: " + dir.u8string());
    if (!fs::is_directory(dir))
        fs::create_directory(dir);
}
struct Stage {
    Path path;
    explicit Stage(Path parent) {
        ensure(parent);
        static atomic<unsigned long> sequence{0};
        for (int i = 0; i < 1000; ++i) {
            path = parent / (".streammii-" + to_string(processId()) + "-" + to_string(sequence++));
            if (fs::create_directory(path))
                return;
        }
        throw runtime_error("Cannot create staging directory");
    }
    ~Stage() {
        error_code ec;
        fs::remove_all(path, ec);
    }
};
inline void publish(const Path &from, const Path &to, bool replace = false) {
#ifdef _WIN32
    if (!MoveFileExW(from.c_str(), to.c_str(),
                     MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0)))
        throw runtime_error("Cannot publish " + to.u8string() + " (Windows error " +
                            to_string(GetLastError()) + ")");
#elif defined(__APPLE__)
    if ((replace ? ::rename(from.c_str(), to.c_str())
                 : renamex_np(from.c_str(), to.c_str(), RENAME_EXCL)) != 0)
        throw system_error(errno, generic_category(), "Cannot publish " + to.string());
#else
    if (renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), replace ? 0 : RENAME_NOREPLACE) !=
        0)
        throw system_error(errno, generic_category(), "Cannot publish " + to.string());
#endif
}
inline void writeReport(Path path, const json &data, bool replace = false) {
    Stage temp(path.parent_path());
    saveJson(temp.path / "new.json", data);
    publish(temp.path / "new.json", path, replace);
}

inline string recordId(const json &value) {
    uint64_t id = 14695981039346656037ull;
    for (unsigned char c : value.dump())
        id = (id ^ c) * 1099511628211ull;
    return to_string(id);
}
