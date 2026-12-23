#pragma once
#include "progress.hpp"
#include "smart.hpp"
#include <future>

inline void convert(const Path &src, const Path &out, const vector<Path> &side, const Media &input,
                    const Options &o, string encoder, const StreamPlan &plan) {
    auto &s = o.settings;
    bool music = ext(out) == ".mp3", avc = s.at("profile") == "h264";
    Args args = {"-v", "error", "-nostdin", "-n", "-xerror", "-i", src.u8string()};
    auto add = [&](Args a) { args.insert(args.end(), a.begin(), a.end()); };
    auto rate = [&](string key) { return to_string(s.at(key).get<int>()) + "k"; };
    int subCount = 0;
    if (!o.quiet)
        add({"-progress", "pipe:1", "-nostats"});
    if (music) {
        add({"-map", "0:a:0"});
        if (plan.audio.at(0))
            add({"-c:a", "copy"});
        else
            add({"-c:a", "libmp3lame", "-b:a", rate("mp3_bitrate"), "-ar", "44100", "-ac", "2"});
    } else {
        for (auto &p : side)
            add({"-i", p.u8string()});
        add({"-map", "0:" + to_string(input.video.at("index").get<int>()), "-map", "0:a?",
             "-map_metadata", "0", "-map_chapters", "0"});
        if (plan.video)
            add({"-c:v", "copy"});
        else {
            add({"-vf", filters(input.video, s.at("max_fps")), "-c:v",
                 avc ? encoders.at(encoder) : "mpeg4", "-bf", "0", "-g", "60", "-b:v",
                 rate("video_bitrate")});
            if (avc && encoder == "cpu")
                add({"-preset", "medium", "-refs", "1"});
            if (avc)
                add({"-profile:v", encoder == "amd" ? "constrained_baseline" : "baseline",
                     "-level:v", "3.0", "-maxrate", rate("video_bitrate"), "-bufsize",
                     to_string(2 * s.at("video_bitrate").get<int>()) + "k"});
        }
        for (size_t i = 0; i < plan.audio.size(); ++i) {
            string spec = ":a:" + to_string(i);
            if (plan.audio[i])
                add({"-c" + spec, "copy"});
            else
                add({"-c" + spec, "aac", "-ac" + spec, "2", "-ar" + spec, "48000", "-b" + spec,
                     rate("audio_bitrate")});
        }
        if (s.at("subtitles") == "keep") {
            static const set<string> textSubs = {"subrip", "ass", "ssa",      "webvtt", "mov_text",
                                                 "text",   "srt", "microdvd", "sami"};
            static const set<string> bitmaps = {"hdmv_pgs_subtitle", "dvd_subtitle",
                                                "dvb_subtitle"};
            for (size_t i = 0; i < input.subs.size(); ++i) {
                string codec = input.subs[i];
                if (!textSubs.count(codec) && !bitmaps.count(codec)) {
                    cerr << "Skipping unsupported subtitle " << codec << "\n";
                    continue;
                }
                add({"-map", "0:s:" + to_string(i), "-c:s:" + to_string(subCount++),
                     bitmaps.count(codec) ? "copy" : "srt"});
            }
            for (size_t i = 0; i < side.size(); ++i) {
                string index = to_string(subCount++);
                add({"-map", to_string(i + 1) + ":s:0", "-c:s:" + index, "srt"});
                string suffix = side[i].stem().u8string().substr(src.stem().u8string().size());
                if (suffix.size() > 1)
                    add({"-metadata:s:s:" + index, "title=" + suffix.substr(1)});
            }
        }
    }
    args.push_back(out.u8string());
    Progress progress(input.duration);
    run(s.at("ffmpeg"), args, s.at("timeout"), [&](const char *bytes, size_t n) {
        if (!o.quiet)
            progress.read(bytes, n);
    });
    if (!o.quiet)
        cout << "Verifying " << out.filename().u8string() << "..." << endl;
    // The encoder has closed the staged file. Both checks are read-only.
    // Always join before publication, cleanup or a retry on another encoder.
    auto metadata = async(launch::async, [&] { return probe(out, o); });
    run(s.at("ffmpeg"),
        {"-v", "error", "-nostdin", "-xerror", "-i", out.u8string(), "-map", "0:v?", "-map", "0:a?",
         "-f", "null", "-"},
        s.at("timeout"));
    auto result = metadata.get();
    if (result.audioTracks.size() != plan.audio.size() || result.subs.size() != size_t(subCount))
        throw runtime_error("Missing output tracks");
    for (const auto &track : result.audioTracks)
        if (track.value("codec_name", "") != (music ? "mp3" : "aac") ||
            track.value("channels", 0) != 2 ||
            track.value("sample_rate", "") != (music ? "44100" : "48000"))
            throw runtime_error("Unexpected output audio format");
    if (!music) {
        auto &v = result.video;
        double dar;
        if (v.is_null() || v.value("width", 0) != 640 ||
            v.value("height", 0) != heightFor(input.video, dar) ||
            v.value("codec_name", "") != (avc ? "h264" : "mpeg4") ||
            v.value("pix_fmt", "") != "yuv420p" ||
            readRatio(v.value("avg_frame_rate", "0")) > s.at("max_fps").get<double>() + 0.1 ||
            (avc && (v.value("level", 999) > 30 ||
                     v.value("profile", "").find("Baseline") == string::npos ||
                     v.value("has_b_frames", 1))))
            throw runtime_error("Unexpected output video format");
    }
    if (input.duration > 0 && result.duration + max(2., input.duration * .01) < input.duration)
        throw runtime_error("Output is shorter than expected");
}
inline int doctor(const Options &o, bool test) {
    for (string name : {"ffprobe", "ffmpeg"}) {
        auto tool = o.settings.at(name).get<string>();
        auto version = run(tool, {"-version"});
        cout << executable(tool).u8string() << "\n"
             << version.substr(0, version.find('\n')) << "\n";
    }
    auto list = run(o.settings.at("ffmpeg"), {"-hide_banner", "-encoders"});
    bool ok = true;
    for (string name :
         {"libx264", "aac", "libmp3lame", "mpeg4", "h264_nvenc", "h264_amf", "h264_qsv"}) {
        bool present = list.find(" " + name + " ") != string::npos;
        if (!present && (name == "libx264" || name == "aac" || name == "libmp3lame"))
            ok = false;
        cout << name << "  " << (present ? "available" : "missing");
        if (present && test && name.find("h264_") == 0) {
            try {
                run(o.settings.at("ffmpeg"),
                    {"-v", "error", "-nostdin", "-f", "lavfi", "-i", "color=size=640x360",
                     "-frames:v", "5", "-c:v", name, "-f", "null", "-"},
                    30);
                cout << " (test passed)";
            } catch (const exception &) {
                checkCancel();
                cout << " (test failed)";
            }
        }
        cout << "\n";
    }
    return ok ? 0 : 1;
}
