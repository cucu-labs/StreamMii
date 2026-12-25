#pragma once
#include "storage.hpp"
#include "queue.hpp"

void config(Options &, json);
void validate(const Options &);

struct QueueLock {
#ifdef _WIN32
    Handle handle;
    bool acquire(const Path &path) {
        handle.h = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        return handle.h != INVALID_HANDLE_VALUE;
    }
#else
    Descriptor handle;
    bool acquire(const Path &path) {
        handle.fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        return handle.fd >= 0 && flock(handle.fd, LOCK_EX | LOCK_NB) == 0;
    }
#endif
};

// Keep the exact queue outside the media library. Completed jobs already have
// durable records, so recovery only needs to replay the queue without --force.
inline Path recoveryDirectory() {
    return userDirectory() / "Unfinished";
}

inline vector<Path> interruptedRuns() {
    vector<Path> runs;
    auto dir = recoveryDirectory();
    if (!fs::is_directory(dir) || linked(dir))
        return runs;
    for (const auto &item : fs::directory_iterator(dir)) {
        auto path = item.path();
        if (ext(path) != ".json" || linked(path) || !item.is_regular_file())
            continue;
        QueueLock available;
        if (available.acquire(path))
            runs.push_back(path);
    }
    sort(runs.rbegin(), runs.rend());
    return runs;
}

inline string runId() {
    return to_string(chrono::system_clock::now().time_since_epoch().count()) + "-" +
           to_string(processId());
}

struct Recovery {
    Path file;
    QueueLock active;
    void start(const Options &o, const vector<Path> &files) {
        if (o.preview || o.inspect)
            return;
        file = o.recovery;
        if (file.empty()) {
            file = recoveryDirectory() / (runId() + ".json");
            json data = {{"library", o.library.u8string()},
                         {"state", o.state.u8string()},
                         {"category", o.category},
                         {"sport", o.sport},
                         {"mode", o.mode},
                         {"people", o.people},
                         {"title", o.title},
                         {"year", o.year},
                         {"season", o.season},
                         {"copy", o.copyOnly},
                         {"settings", o.settings}};
            data["files"] = json::array();
            for (const auto &src : files)
                data["files"].push_back(src.u8string());
            writeReport(file, data);
        }
        if (!active.acquire(file))
            throw runtime_error("Cannot lock recovery file. Is this batch already running?");
    }
    void finish() {
        if (file.empty())
            return;
        active.handle.close();
        fs::remove(file);
    }
};

inline Options restoreRun(const Path &path, const Options &defaults) {
    auto data = json::parse(ifstream(path));
    Options o;
    o.recovery = path;
    o.library = fs::u8path(data.at("library").get<string>());
    o.state = fs::u8path(data.at("state").get<string>());
    o.category = data.at("category");
    o.sport = data.at("sport");
    o.mode = data.at("mode");
    o.people = data.at("people");
    o.title = data.at("title");
    o.year = data.at("year");
    o.season = data.at("season");
    o.copyOnly = data.at("copy");
    auto settings = data.at("settings");
    // Never launch a binary chosen by a saved queue.
    for (string tool : {"ffmpeg", "ffprobe"})
        settings[tool] = defaults.settings.at(tool);
    config(o, settings);
    validate(o);
    for (auto &entry : data.at("files")) {
        auto file = fs::u8path(entry.get<string>());
        if (!file.is_absolute() || !fs::is_regular_file(file))
            throw runtime_error("Restore missing input before resuming: " + file.u8string());
        o.inputs.push_back(file);
    }
    if (o.inputs.empty() || !o.library.is_absolute() || !o.state.is_absolute())
        throw runtime_error("Incomplete recovery file");
    o.priority = o.inputs;
    return o;
}
