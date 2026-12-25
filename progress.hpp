#pragma once
#include "process.hpp"
struct Progress {
    Progress(double length, string prefix, bool silent)
        : label(move(prefix)), quiet(silent), duration(length) {}
    string label;
    bool quiet;
    double duration, seconds = 0, frames = 0;
    chrono::steady_clock::time_point start = chrono::steady_clock::now();
    string pending;
    void read(const char *chunk, size_t count) {
        pending.append(chunk, count);
        size_t pos;
        while ((pos = pending.find('\n')) != string::npos) {
            string line = pending.substr(0, pos);
            pending.erase(0, pos + 1);
            if (line.rfind("out_time_us=", 0) == 0 || line.rfind("out_time_ms=", 0) == 0)
                seconds = max(0., atof(line.c_str() + 12) / 1e6);
            if (line.rfind("frame=", 0) == 0)
                frames = atof(line.c_str() + 6);
            if (quiet || line.rfind("progress=", 0) != 0)
                continue;
            bool end = line.find("end") != string::npos;
            double elapsed =
                max(0.001, chrono::duration<double>(chrono::steady_clock::now() - start).count());
            int pct = end ? 100 : duration > 0 ? int(min(99., 100 * seconds / duration)) : 0;
            string eta =
                end ? "0s"
                : seconds > 0 && duration > 0
                    ? to_string((long long)ceil(max(0., duration - seconds) * elapsed / seconds)) +
                          "s"
                    : "--";
            lock_guard<mutex> guard(consoleMutex);
            cout << (label.empty() ? "\r" : label + " ") << "[" << string(pct / 5, '#')
                 << string(20 - pct / 5, ' ') << "] "
                 << (duration > 0 || end ? to_string(pct) + "%" : "--%") << "  ETA " << eta;
            if (frames > 0)
                cout << "  " << (long long)round(frames / elapsed) << " fps";
            cout << "       " << flush;
            if (end || !label.empty())
                cout << "\n";
        }
    }
};
