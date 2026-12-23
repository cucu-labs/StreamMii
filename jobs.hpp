#pragma once
#include "media.hpp"
#include <deque>
#include <thread>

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
    fs::create_directory(dir);
}
struct Stage {
    Path path;
    explicit Stage(Path parent) {
        ensure(parent);
        for (int i = 0; i < 1000; ++i) {
            path = parent / (".streammii-" + to_string(GetCurrentProcessId()) + "-" + to_string(i));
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
    if (!MoveFileExW(from.c_str(), to.c_str(),
                     MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0)))
        throw runtime_error("Cannot publish " + to.u8string() + " (Windows error " +
                            to_string(GetLastError()) + ")");
}
inline void writeReport(Path path, const json &data, bool replace = false) {
    Stage temp(path.parent_path());
    saveJson(temp.path / "new.json", data);
    publish(temp.path / "new.json", path, replace);
}
inline bool sameBytes(Path src, Path dst) {
    ifstream a(src, ios::binary), b(dst, ios::binary);
    char x[65536], y[65536];
    while (a && b) {
        checkCancel();
        a.read(x, sizeof x);
        b.read(y, sizeof y);
        if (a.gcount() != b.gcount() || memcmp(x, y, (size_t)a.gcount()))
            return false;
    }
    return a.eof() && b.eof() && !a.bad() && !b.bad();
}
inline vector<Path> targets(Path base, const Path &src, const vector<Path> &side, int index) {
    auto stem = base.stem().u8string();
    if (index > 1)
        stem += " (" + to_string(index) + ")";
    vector<Path> paths = {base.parent_path() / fs::u8path(stem + ext(base))};
    for (auto &p : side)
        paths.push_back(base.parent_path() / fs::u8path(stem + p.filename().u8string().substr(
                                                                   src.stem().u8string().size())));
    return paths;
}
inline wstring pathKey(Path p) {
    auto key = p.native();
    CharLowerBuffW(key.data(), (DWORD)key.size());
    return key;
}
inline string job(const Path &src, const Options &o, set<wstring> &reserved, json &row,
                  const Media &input, SubtitleIndex &subtitles) {
    bool music = audioExt.count(ext(src));

    if (music ? !input.audio : input.video.is_null())
        throw runtime_error("No matching media stream");
    if (!music && !o.copyOnly) {
        string tr = input.video.value("color_transfer", "");
        if (tr == "smpte2084" || tr == "arib-std-b67")
            throw runtime_error("HDR input needs tone mapping first");
    }
    auto side = music || o.settings.at("subtitles") == "none" ? vector<Path>{} : subtitles.find(src);
    auto base = destination(src, o, input.tags);
    auto sources = side;
    sources.insert(sources.begin(), src);
    json signature = {{"source", stamps(sources)},
                      {"destination", base.u8string()},
                      {"copy", o.copyOnly},
                      {"settings", o.settings}};
    uint64_t id = 14695981039346656037ull;
    for (unsigned char c : signature.dump())
        id = (id ^ c) * 1099511628211ull;
    Path record = o.state / "jobs" / (to_string(id) + ".json");
    if (!o.force && fs::is_regular_file(record)) {
        auto old = json::parse(ifstream(record), nullptr, false);
        if (!old.is_discarded() && old["job"] == signature && old["files"].is_array() &&
            old["files"].size() == sources.size()) {
            auto paths = targets(base, src, side, old.value("index", 1));
            if (all_of(paths.begin(), paths.end(),
                       [](auto &p) { return !linked(p) && fs::is_regular_file(p); }) &&
                old["files"] == stamps(paths)) {
                row["output"] = paths.front().u8string();
                return "skipped";
            }
        }
    }
    int index = 1;
    vector<Path> paths;
    for (;; ++index) {
        checkCancel();
        paths = targets(base, src, side, index);
        if (none_of(paths.begin(), paths.end(), [&](auto &p) {
                return fs::exists(p) || linked(p) || reserved.count(pathKey(p));
            }))
            break;
    }
    for (auto &p : paths)
        reserved.insert(pathKey(p));
    row["output"] = paths.front().u8string();
    if (o.preview)
        return "preview";
    Stage stage(base.parent_path());
    vector<Path> temp;
    for (auto &p : paths)
        temp.push_back(stage.path / p.filename());
    for (size_t i = o.copyOnly ? 0 : 1; i < paths.size(); ++i) {
        fs::copy_file(sources[i], temp[i]);
        if (!sameBytes(sources[i], temp[i]))
            throw runtime_error("Copy verification failed");
    }
    if (!o.copyOnly) {
        string encoder = o.settings.at("encoder");
        try {
            convert(src, temp[0], side, input, o, encoder);
        } catch (const exception &e) {
            checkCancel();
            if (music || encoder == "cpu" || o.settings.at("profile") != "h264")
                throw;
            cerr << e.what() << ". Retrying on CPU.\n";
            fs::remove(temp[0]);
            convert(src, temp[0], side, input, o, "cpu");
            row["fallback"] = true;
        }
    }
    checkCancel();
    if (signature["source"] != stamps(sources))
        throw runtime_error("Input changed during processing");
    size_t moved = 0;
    try {
        for (; moved < paths.size(); ++moved)
            publish(temp[moved], paths[moved]);
        writeReport(record, {{"job", signature}, {"files", stamps(paths)}, {"index", index}}, true);
    } catch (...) {
        while (moved) {
            error_code ec;
            fs::remove(paths[--moved], ec);
        }
        throw;
    }
    return o.copyOnly ? "copied" : "converted";
}
// Preview can use more workers on larger machines. Limit both the number
// of external processes and the amount of work queued before cancellation.
inline size_t previewWorkers() {
    size_t workers = clamp(thread::hardware_concurrency() / 2, 1u, 12u);
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory))
        workers = min(workers, max<size_t>(1, memory.ullAvailPhys / (256ull << 20)));
    return workers;
}

struct InputProbe {
    json before;
    Media media;
};

inline int batch(Options o) {
    o.library = fs::absolute(o.library).lexically_normal();
    o.state = o.state.empty() ? o.library / ".streammii" : fs::absolute(o.state).lexically_normal();
    if (!o.report.empty() && !o.preview && fs::exists(o.report))
        throw runtime_error("Report already exists");
    map<wstring, Path> files;
    set<wstring> reserved;
    for (auto &p : o.inputs) {
        auto src = fs::absolute(p).lexically_normal();
        if (!fs::exists(src) || linked(src) || within(src, o.library) || within(src, o.state))
            throw runtime_error("Invalid input or inside library/state: " + src.u8string());
        scan(src, o, files);
    }
    if (files.empty()) {
        cout << "No matching files.\n";
        return 0;
    }
    json rows = json::array();
    int failed = 0, skipped = 0;
    // Only metadata reads run ahead. Conversion, collision handling and
    // publication stay in input order. For real runs prefetch one file.
    const size_t window = o.preview ? previewWorkers() : 2;
    const auto policy = files.size() == 1 ? launch::deferred : launch::async;
    SubtitleIndex subtitles;
    deque<future<InputProbe>> pending;
    auto nextFile = files.begin();
    for (auto &entry : files) {
        while (nextFile != files.end() && pending.size() < window) {
            auto file = nextFile++->second;
            pending.emplace_back(async(policy, [file, &o] {
                checkCancel();
                return InputProbe{stamp(file), probe(file, o)};
            }));
        }
        auto current = move(pending.front());
        pending.pop_front();
        checkCancel();
        auto &src = entry.second;
        json row = {{"source", src.u8string()}};
        if (!o.quiet)
            cout << "[" << rows.size() + 1 << "/" << files.size() << "] "
                 << src.filename().u8string() << endl;
        try {
            auto input = current.get();
            if (linked(src) || input.before != stamp(src))
                throw runtime_error("Input changed while waiting for processing");
            auto status = job(src, o, reserved, row, input.media, subtitles);
            row["status"] = status;
            if (status == "skipped")
                ++skipped;
            cout << status << "  " << row["output"].get<string>() << "\n";
        } catch (const exception &e) {
            checkCancel();
            ++failed;
            row["status"] = "failed";
            row["error"] = e.what();
            cerr << src.u8string() << "  " << e.what() << "\n";
        }
        rows.push_back(row);
    }
    cout << files.size() << " total, " << skipped << " skipped, " << failed << " failed.\n";
    if (!o.preview) {
        auto name = to_string(chrono::high_resolution_clock::now().time_since_epoch().count()) +
                    "-" + to_string(GetCurrentProcessId()) + ".json";
        writeReport(o.state / "reports" / name, rows);
        if (!o.report.empty())
            writeReport(fs::absolute(o.report), rows);
    }
    return failed ? 1 : 0;
}
