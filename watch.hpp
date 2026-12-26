#pragma once
#include "jobs.hpp"

// Give downloads and Explorer copies time to settle. Include external subtitles
// in the snapshot so adding a translation later also queues the video.
inline int watchFolders(Options o) {
    setRoots(o);
    for (const auto &folder : o.inputs)
        if (!fs::is_directory(folder))
            throw runtime_error("Watch needs input folders");
    if (o.force || !o.retryReport.empty() || !o.report.empty() || o.preview)
        throw runtime_error("Watch cannot use --force, --retry-failed, --report or --dry-run");
    struct Seen {
        json files;
        bool processed = false;
    };
    map<Path, Seen> previous;
    logLine("Watching existing and new files. Press Ctrl+C to stop.");
    while (!cancelled) {
        checkCancel();
        vector<Path> queue;
        try {
            queue = fileQueue(o);
        } catch (const fs::filesystem_error &e) {
            if (e.code() != errc::no_such_file_or_directory)
                throw;
            this_thread::sleep_for(chrono::milliseconds(500));
            continue;
        }
        SubtitleIndex subtitles;
        map<Path, Seen> current;
        Options ready = o;
        ready.inputs.clear();
        for (auto &file : queue) {
            checkCancel();
            try {
                vector<Path> group{file};
                if (!audioExt.count(ext(file)) && o.settings.at("subtitles") == "keep") {
                    auto side = subtitles.find(file);
                    group.insert(group.end(), side.begin(), side.end());
                }
                auto &entry = current[file];
                entry.files = stamps(group);
                auto last = previous.find(file);
                if (last == previous.end() || entry.files != last->second.files)
                    continue;
                entry.processed = last->second.processed;
                if (entry.processed)
                    continue;
                if (!all_of(group.begin(), group.end(), [](const Path &p) {
#ifdef _WIN32
                        Handle read(CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                                OPEN_EXISTING, 0, nullptr));
                        return read.h != INVALID_HANDLE_VALUE;
#else
                        Descriptor reader;
                        reader.fd = open(p.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
                        return reader.fd >= 0 && flock(reader.fd, LOCK_SH | LOCK_NB) == 0;
#endif
                    }))
                    continue;
                ready.inputs.push_back(file);
                entry.processed = true;
            } catch (const fs::filesystem_error &) {
                // A download was renamed or removed during this pass.
                current.erase(file);
            }
        }
        if (!ready.inputs.empty()) {
            try {
                batch(ready);
            } catch (const exception &e) {
                checkCancel();
                if (all_of(ready.inputs.begin(), ready.inputs.end(),
                           [](const Path &file) { return fs::is_regular_file(file); }))
                    throw;
                cerr << e.what() << "\n";
                for (auto &file : ready.inputs)
                    current.erase(file);
            }
        }
        previous.swap(current);
        for (int i = 0; i < 30 && !cancelled; ++i)
            this_thread::sleep_for(chrono::milliseconds(100));
    }
    return 130;
}
