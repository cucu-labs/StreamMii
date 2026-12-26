#pragma once
#include "media.hpp"
#include "workers.hpp"
#include "queue.hpp"
#include <deque>
#include <thread>

#include "analysis.hpp"
#include "recovery.hpp"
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
struct Job {
    Path src, record;
    vector<Path> side, sources, paths;
    json signature, row;
    int index = 1;
    Media input;
    StreamPlan plan;

    explicit Job(const Path &path) : src(path), row({{"source", path.u8string()}}) {}

    void prepare(const Options &o, set<PathKey> &reserved, InputProbe info,
                 SubtitleIndex &subtitles) {
        if (linked(src) || info.before != stamp(src))
            throw runtime_error("Input changed while waiting for processing");
        row["cached"] = info.cached;
        auto &media = info.media;
        bool music = audioExt.count(ext(src));

        if (music ? media.audioTracks.empty() : media.video.is_null())
            throw runtime_error("No matching media stream");
        if (!music && !o.copyOnly) {
            if (isHDR(media.video) && !o.settings.at("tone_map").get<bool>())
                throw runtime_error("HDR input needs tone mapping first");
        }
        side = music || o.settings.at("subtitles") == "none" ? vector<Path>{} : subtitles.find(src);
        Path base;
        if (!o.inspect) {
            base = destination(src, o, media.tags);
            sources = side;
            sources.insert(sources.begin(), src);
            signature = {{"source", stamps(sources)},
                         {"destination", base.u8string()},
                         {"copy", o.copyOnly},
                         {"settings", o.settings}};
            if (signature.at("source").at(0) != info.before)
                throw runtime_error("Input changed during scan");
            // 0.0.6 completion records already contain valid, verified outputs.
            // Metadata changes are reflected in the destination. A forced re-encode
            // must not reuse a record produced by copying compatible tracks.
            auto &keySettings = signature["settings"];
            for (string key : {"online_metadata", "jobs", "hwaccel", "check_updates"})
                keySettings.erase(key);
            for (string key : {"sample", "tone_map", "normalize", "crop"})
                if (keySettings[key] == false)
                    keySettings.erase(key);
            if (keySettings["language"] == "")
                keySettings.erase("language");
            keySettings.erase("smart");
            if (!o.copyOnly && !o.settings.at("smart").get<bool>())
                keySettings["reencode"] = true;
            record = o.state / "jobs" / (recordId(signature) + ".json");
            if (!o.force && fs::is_regular_file(record)) {
                auto old = json::parse(ifstream(record), nullptr, false);
                if (!old.is_discarded() && old["job"] == signature && old["files"].is_array() &&
                    old["files"].size() == sources.size()) {
                    paths = targets(base, src, side, old.value("index", 1));
                    if (all_of(paths.begin(), paths.end(),
                               [](auto &p) { return !linked(p) && fs::is_regular_file(p); }) &&
                        old["files"] == stamps(paths)) {
                        row["output"] = paths.front().u8string();
                        if (!info.cached && !o.preview)
                            info.save();
                        row["status"] = "skipped";
                        return;
                    }
                }
            }
        }
        bool hadRates = info.rates.has_value() && !info.measured;
        auto language = o.settings.at("language").get<string>();
        // Keep the original probe in the cache even when a track is selected.
        Media raw;
        if (!music && !o.copyOnly && !language.empty() && !media.audioTracks.empty()) {
            raw = media;
            auto &tracks = media.audioTracks;
            tracks.erase(remove_if(tracks.begin(), tracks.end(),
                                   [&](const json &track) {
                                       return !track.contains("tags") ||
                                              lower(track.at("tags").value("language", "")) !=
                                                  language;
                                   }),
                         tracks.end());
            if (tracks.empty())
                throw runtime_error("No audio track tagged " + language);
        }
        if (!o.copyOnly) {
            plan = planStreams(src, media, o, info.rates);
            row["plan"] = plan.describe();
        }
        if (info.before != stamp(src))
            throw runtime_error("Input changed during scan");
        if (!o.preview && (!info.cached || (!hadRates && info.rates))) {
            if (raw.video.is_null())
                info.save();
            else {
                swap(media, raw);
                info.save();
                swap(media, raw);
            }
        }
        if (o.settings.at("sample").get<bool>())
            media.duration = media.duration > 0 ? min(30., media.duration) : 30.;
        double sideBytes = 0;
        for (auto &p : side)
            sideBytes += fs::file_size(p);
        row["estimated_bytes"] = estimate(src, info, plan, o, sideBytes);
        row["source_bytes"] = info.before.at("size").get<double>() + sideBytes;
        if (o.inspect) {
            row["status"] = compatibility(src, media, plan, side, o);
            return;
        }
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
        if (!o.copyOnly && !o.quiet)
            logLine("Plan: " + plan.describe());
        if (o.preview)
            row["status"] = "preview";
        else
            input = move(media);
    }

    void execute(const Options &o, EncoderSelection &selection) {
        bool music = audioExt.count(ext(src)) != 0;
        if (!music && !o.copyOnly && o.settings.at("crop").get<bool>()) {
            auto filter = detectBorders(src, input, o);
            input.video["border_filter"] = filter;
            row["crop"] = filter;
        }
        Stage stage(paths.front().parent_path());
        vector<Path> temp;
        for (auto &p : paths)
            temp.push_back(stage.path / p.filename());
        for (size_t i = o.copyOnly ? 0 : 1; i < paths.size(); ++i) {
            fs::copy_file(sources[i], temp[i]);
            if (!sameBytes(sources[i], temp[i]))
                throw runtime_error("Copy verification failed");
        }
        if (!o.copyOnly) {
            string encoder = music || plan.video ? "cpu" : selection.select(o);
            bool softwareOnly = false;
            for (;;) {
                string decoder =
                    softwareOnly || music || plan.video ? "" : decoderFor(input, encoder, o);
                try {
                    row["frames"] = convert(src, temp[0], side, input, o, encoder, plan, decoder);
                    row["decoder"] = decoder.empty() ? "software" : decoder;
                    if (music || plan.video)
                        row["decoder"] = "none";
                    row["video"] = music                                 ? "none"
                                   : plan.video                          ? "copy"
                                   : o.settings.at("profile") == "mpeg4" ? "mpeg4"
                                                                         : encoders.at(encoder);
                    row["audio_copy"] = plan.audio;
                    break;
                } catch (const exception &e) {
                    checkCancel();
                    if (!decoder.empty()) {
                        cerr << e.what() << ". Retrying with software decoding.\n";
                        softwareOnly = true;
                    } else if (plan.copies()) {
                        cerr << e.what() << ". Retrying without stream copy.\n";
                        plan.video = false;
                        fill(plan.audio.begin(), plan.audio.end(), false);
                        if (!music)
                            encoder = selection.select(o);
                    } else if (encoder != "cpu") {
                        cerr << e.what() << ". Retrying on CPU.\n";
                        encoder = "cpu";
                        selection.useCPU();
                    } else
                        throw;
                    fs::remove(temp[0]);
                    row["fallback"] = true;
                }
            }
        }
        checkCancel();
        if (signature["source"] != stamps(sources))
            throw runtime_error("Input changed during processing");
        double outputBytes = 0;
        for (const auto &file : temp)
            outputBytes += fs::file_size(file);
        row["output_bytes"] = outputBytes;
        size_t moved = 0;
        try {
            for (; moved < paths.size(); ++moved)
                publish(temp[moved], paths[moved]);
            writeReport(record, {{"job", signature}, {"files", stamps(paths)}, {"index", index}},
                        true);
        } catch (...) {
            while (moved) {
                error_code ec;
                fs::remove(paths[--moved], ec);
            }
            throw;
        }
        row["status"] = o.copyOnly ? "copied" : "converted";
    }
};
// Preview can use more workers on larger machines. Limit both the number
// of external processes and the amount of work queued before cancellation.
inline size_t previewWorkers() {
    size_t workers = clamp(thread::hardware_concurrency() / 2, 1u, 12u);
#ifdef _WIN32
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory))
        workers = min(workers, max<size_t>(1, memory.ullAvailPhys / (256ull << 20)));
#endif
    return workers;
}

inline int batch(Options o, vector<Path> *failures = nullptr, vector<Path> *needed = nullptr) {
    auto begin = chrono::steady_clock::now();
    setRoots(o);
    if (o.inspect)
        o.settings["smart"] = true;
    if (!o.report.empty() && !o.preview && fs::exists(o.report))
        throw runtime_error("Report already exists");
    set<PathKey> reserved;
    auto files = fileQueue(o);
    if (files.empty()) {
        cout << "No matching files.\n";
        return 0;
    }
    if (o.settings.at("jobs") == "auto") {
        o.settings["jobs"] = min(files.size(), size_t(chooseWorkers(o)));
        logLine("Automatic workers: " + o.settings.at("jobs").dump());
    }
    Recovery recovery;
    recovery.start(o, files);
    json tool;
    try {
        tool = stamp(executable(o.settings.at("ffprobe")));
    } catch (const exception &) {
        checkCancel();
    }
    // Reserve destinations on this thread in queue order. Workers only touch
    // their own staged files and result row. The futures join before teardown.
    size_t workers = o.settings.at("jobs");
    size_t window = o.preview || o.inspect ? previewWorkers() : workers + 1;
    auto policy = files.size() == 1 ? launch::deferred : launch::async;
    SubtitleIndex subtitles;
    EncoderSelection selection;
    vector<json> rows(files.size());
    deque<future<InputProbe>> pending;
    vector<future<void>> active;
    auto waitForSlot = [&] {
        while (active.size() >= workers) {
            checkCancel();
            auto done = find_if(active.begin(), active.end(), [](auto &task) {
                return task.wait_for(chrono::milliseconds(0)) == future_status::ready;
            });
            if (done == active.end()) {
                active.front().wait_for(chrono::milliseconds(10));
                continue;
            }
            done->get();
            active.erase(done);
        }
    };
    auto next = files.begin();
    for (size_t i = 0; i < files.size(); ++i) {
        while (next != files.end() && pending.size() < window) {
            auto path = *next++;
            pending.push_back(async(policy, [path, &o, &tool] {
                auto info = inspectInput(path, o, tool);
                if (!o.copyOnly && !info.rates && (o.inspect || o.preview) &&
                    (!info.media.video.is_null() ||
                     (audioExt.count(ext(path)) && !info.media.audioTracks.empty()))) {
                    planStreams(path, info.media, o, info.rates);
                    info.measured = info.rates.has_value();
                }
                return info;
            }));
        }
        waitForSlot();
        auto current = move(pending.front());
        pending.pop_front();
        checkCancel();
        auto &src = files[i];
        Job job(src);
        if (!o.quiet && !o.inspect)
            logLine("[" + to_string(i + 1) + "/" + to_string(files.size()) + "] " +
                    src.filename().u8string());
        auto fail = [src](json &row, const exception &e) {
            checkCancel();
            row["status"] = "failed";
            row["error"] = e.what();
            lock_guard<mutex> lock(consoleMutex);
            cerr << src.u8string() << "  " << e.what() << "\n";
        };
        try {
            job.prepare(o, reserved, current.get(), subtitles);
        } catch (const exception &e) {
            fail(job.row, e);
        }
        if (job.row.contains("status")) {
            if (o.inspect) {
                if (!o.quiet)
                    logLine("[" + job.row.at("status").get<string>() + "] " + src.u8string());
            } else if (job.row.at("status") != "failed") {
                logLine(job.row.at("status").get<string>() + "  " +
                        job.row.at("output").get<string>());
            }
            rows[i] = move(job.row);
            continue;
        }
        auto work = [&, i, job = move(job), fail]() mutable {
            try {
                checkCancel();
                job.execute(o, selection);
                logLine(job.row.at("status").get<string>() + "  " +
                        job.row.at("output").get<string>());
            } catch (const exception &e) {
                fail(job.row, e);
            }
            rows[i] = move(job.row);
        };
        if (workers == 1)
            work();
        else
            active.push_back(async(launch::async, move(work)));
    }
    for (auto &worker : active)
        worker.get();
    checkCancel();
    map<string, size_t> counts;
    double estimateBytes = 0, delta = 0, frames = 0;
    size_t unknown = 0, cached = 0;
    for (size_t i = 0; i < files.size(); ++i) {
        auto &row = rows[i];
        string status = row.at("status");
        ++counts[status];
        if (row.value("cached", false))
            ++cached;
        if (status == "failed") {
            if (failures)
                failures->push_back(files[i]);
            continue;
        }
        if (status == "skipped" || (o.inspect && status == "OK"))
            continue;
        if (needed)
            needed->push_back(files[i]);
        double bytes = row.at("estimated_bytes");
        if (bytes < 0)
            ++unknown;
        else
            estimateBytes += bytes;
        if (row.contains("output_bytes")) {
            delta += row.at("source_bytes").get<double>() - row.at("output_bytes").get<double>();
            frames += row.value("frames", 0.);
        }
    }
    double elapsed = chrono::duration<double>(chrono::steady_clock::now() - begin).count();
    ostringstream summary;
    summary << fixed << setprecision(2);
    if (o.inspect) {
        summary << "\nScanned " << files.size() << " files in " << elapsed << "s\n"
                << "[OK]    " << counts["OK"] << " match the target format\n"
                << "[COPY]  " << counts["COPY"] << " remux / subtitles only\n"
                << "[AUDIO] " << counts["AUDIO"] << " audio conversion\n"
                << "[VIDEO] " << counts["VIDEO"] << " video conversion\n"
                << "[ERR]   " << counts["failed"] << " unreadable or unsupported\n";
    } else {
        summary << files.size() << " total, " << counts["skipped"] << " skipped, "
                << counts["failed"] << " failed.\n"
                << "Elapsed: " << elapsed << "s";
        if (frames && elapsed > 0)
            summary << "  |  " << frames / elapsed << " fps overall";
        if (!o.preview)
            summary << "  |  " << sizeLabel(abs(delta)) << (delta < 0 ? " larger" : " saved");
        summary << "\n";
    }
    if (o.inspect || o.preview) {
        summary << "Estimated output: " << sizeLabel(estimateBytes);
        if (unknown)
            summary << " + " << unknown << " unknown";
        summary << "\n";
    }
    if (cached)
        summary << cached << " cached probes\n";
    cout << summary.str() << flush;
    if (!o.preview) {
        if (!o.inspect)
            writeReport(o.state / "reports" / (runId() + ".json"), rows);
        if (!o.report.empty())
            writeReport(fs::absolute(o.report), rows);
        recovery.finish();
    }
    return counts["failed"] ? 1 : 0;
}
