#pragma once
#include "progress.hpp"
#include "smart.hpp"
#include "filters.hpp"
#include <future>
#include <thread>

// Leave scaling, filters and encoding unchanged when decoding on the GPU.
inline string decoderFor(const Media &media, const string &encoder, const Options &o) {
    auto mode = o.settings.at("hwaccel").get<string>();
    if (mode == "off")
        return "";
    if (mode != "auto")
        return mode;
    const auto &v = media.video;
    static const set<string> codecs{"h264", "hevc", "av1", "vp9"};
    if (encoder == "cpu" || v.value("width", 0) < 1920 || !codecs.count(v.value("codec_name", "")))
        return "";
#ifdef _WIN32
    return encoder == "nvidia" ? "cuda" : "d3d11va";
#else
    return encoder == "nvidia" ? "cuda" : "";
#endif
}

inline uint64_t convert(const Path &src, const Path &out, const vector<Path> &side,
                        const Media &input, const Options &o, string encoder,
                        const StreamPlan &plan, const string &decoder) {
    auto &s = o.settings;
    bool music = ext(out) == ".mp3", avc = s.at("profile") == "h264";
    Args args = {"-v", "error", "-nostdin", "-n", "-xerror"};
    auto add = [&](Args a) { args.insert(args.end(), a.begin(), a.end()); };
    auto rate = [&](string key) { return to_string(s.at(key).get<int>()) + "k"; };
    int subCount = 0;
    if (encoder == "vaapi")
        add({"-vaapi_device", "/dev/dri/renderD128"});
    if (!decoder.empty())
        add({"-hwaccel", decoder});
    add({"-i", src.u8string(), "-progress", "pipe:1", "-nostats"});
    if (music) {
        add({"-map", "0:a:0"});
        if (plan.audio.at(0))
            add({"-c:a", "copy"});
        else
            add({"-c:a", "libmp3lame", "-b:a", rate("mp3_bitrate"), "-ar", "44100", "-ac", "2"});
    } else {
        for (auto &p : side)
            add({"-i", p.u8string()});
        add({"-map", "0:" + to_string(input.video.at("index").get<int>()), "-map_metadata", "0",
             "-map_chapters", "0"});
        for (auto &track : input.audioTracks)
            add({"-map", "0:" + to_string(track.at("index").get<int>())});
        if (plan.video)
            add({"-c:v", "copy"});
        else {
            add({"-vf",
                 videoFilters(input, o) + (encoder == "vaapi" ? ",format=nv12,hwupload" : ""),
                 "-c:v", avc ? encoders.at(encoder) : "mpeg4", "-bf", "0", "-g", "60", "-b:v",
                 rate("video_bitrate")});
            if (avc && encoder == "cpu")
                add({"-preset", "medium", "-refs", "1"});
            if (avc)
                add({"-profile:v",
                     (encoder == "amd" || encoder == "vaapi") ? "constrained_baseline" : "baseline",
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
    if (s.at("normalize").get<bool>() && !plan.audio.empty())
        add({"-af", "loudnorm=I=-16:LRA=11:TP=-1.5"});
    // Output options must follow every input, including sidecar subtitles.
    if (s.at("sample").get<bool>())
        add({"-t", "30"});
    args.push_back(out.u8string());
    Progress progress(input.duration, s.at("jobs") == 1 ? "" : src.filename().u8string(), o.quiet);
    run(s.at("ffmpeg"), args, s.at("timeout"),
        [&](const char *bytes, size_t n) { progress.read(bytes, n); });
    if (!o.quiet)
        logLine("Verifying " + out.filename().u8string() + "...");
    // The encoder has closed the staged file. Both checks are read-only.
    // Always join before publication, cleanup or a retry on another encoder.
    auto metadata = async(launch::async, [&] { return probe(out, o, true); });
    Args verify{"-v", "error", "-nostdin", "-xerror"};
    // Avoid spawning a full set of decoder threads for every concurrent check.
    int workers = s.at("jobs");
    if (workers > 1 && !music)
        verify.insert(
            verify.end(),
            {"-threads:v",
             to_string(clamp(thread::hardware_concurrency() / unsigned(workers), 1u, 8u))});
    verify.insert(verify.end(),
                  {"-i", out.u8string(), "-map", "0:v?", "-map", "0:a?", "-f", "null", "-"});
    run(s.at("ffmpeg"), verify, s.at("timeout"));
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
    return uint64_t(progress.frames);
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
