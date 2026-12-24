#pragma once
#include "library.hpp"

inline wstring pathKey(const Path &p) {
    auto key = p.native();
    CharLowerBuffW(key.data(), (DWORD)key.size());
    return key;
}

inline void setRoots(Options &o) {
    if (o.inspect && o.library.empty())
        return;
    o.library = fs::absolute(o.library).lexically_normal();
    o.state = o.state.empty() ? o.library / ".streammii" : fs::absolute(o.state).lexically_normal();
}

// Re-scan before each run. A saved order or report can filter the caller's
// inputs but never add a path outside the selected source folders.
inline vector<Path> fileQueue(const Options &o) {
    map<wstring, Path> found;
    for (const auto &p : o.inputs) {
        auto src = fs::absolute(p).lexically_normal();
        if (!fs::exists(src) || linked(src) || within(src, o.library) || within(src, o.state))
            throw runtime_error("Invalid input or inside library/state: " + src.u8string());
        scan(src, o, found);
    }
    auto priority = o.priority;
    if (!o.retryReport.empty()) {
        auto report = json::parse(ifstream(o.retryReport));
        if (!report.is_array())
            throw runtime_error("Expected a StreamMii batch report");
        for (const auto &row : report)
            if (row.at("status") == "failed")
                priority.push_back(fs::u8path(row.at("source").get<string>()));
    }
    vector<Path> queue;
    for (const auto &path : priority) {
        auto item = found.find(pathKey(path));
        if (item == found.end()) {
            if (o.retryOnly || !o.retryReport.empty())
                throw runtime_error("Failed input missing or outside this batch: " +
                                    path.u8string());
            continue;
        }
        queue.push_back(item->second);
        found.erase(item);
    }
    if (!o.retryOnly && o.retryReport.empty())
        for (auto &entry : found)
            queue.push_back(entry.second);
    if (o.order == "reverse")
        reverse(queue.begin(), queue.end());
    else if (o.order == "smallest" || o.order == "largest") {
        map<Path, uintmax_t> sizes;
        for (auto &file : queue)
            sizes[file] = fs::file_size(file);
        stable_sort(queue.begin(), queue.end(), [&](const Path &a, const Path &b) {
            return o.order == "smallest" ? sizes.at(a) < sizes.at(b) : sizes.at(a) > sizes.at(b);
        });
    } else if (o.order != "name")
        throw runtime_error("Order must be name, reverse, smallest or largest");
    return queue;
}
