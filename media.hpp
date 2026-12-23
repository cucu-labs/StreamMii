#pragma once
#include "library.hpp"
#include <future>
struct Media {
    json video, tags;
    vector<string> subs;
    int audio = 0;
    double duration = 0;
};
inline double readRatio(string value) {
    double a = 0, b = 1;
    char sep;
    istringstream in(value);
    in >> a;
    if (in >> sep)
        in >> b;
    return b > 0 ? a / b : 0;
}
inline Media probe(const Path &file, const Options &o) {
    Media info;
    auto data = json::parse(
        run(o.settings.at("ffprobe"),
            {"-v", "error", "-show_streams", "-show_format", "-of", "json", file.u8string()},
            o.settings.at("timeout")));
    info.tags = data["format"]["tags"];
    info.duration = readRatio(data["format"].value("duration", "0"));
    for (auto &s : data["streams"]) {
        auto kind = s.value("codec_type", "");
        if (kind == "video" && info.video.is_null() &&
            s["disposition"].value("attached_pic", 0) == 0)
            info.video = s;
        if (kind == "audio")
            ++info.audio;
        if (kind == "subtitle")
            info.subs.push_back(s.value("codec_name", "unknown"));
    }
    return info;
}
inline int heightFor(const json &video, double &dar) {
    double sar = readRatio(video.value("sample_aspect_ratio", "1"));
    dar = (sar > 0 ? sar : 1) * video.at("width").get<int>() / video.at("height").get<int>();
    if (!(dar > 0 && isfinite(dar)))
        throw runtime_error("Invalid aspect ratio");
    int rotation =
        video.contains("tags") ? int(readRatio(video.at("tags").value("rotate", "0"))) : 0;
    if (video.contains("side_data_list"))
        for (auto &side : video.at("side_data_list"))
            rotation = side.value("rotation", rotation);
    if (abs(rotation) % 180 == 90)
        dar = 1 / dar;
    return dar >= 1.55 ? 360 : 480;
}
inline string filters(const json &v, double maxfps) {
    double dar;
    int h = heightFor(v, dar);
    int w1 = max(2, 2 * int(round(min(640., dar * h) / 2))),
        h1 = max(2, 2 * int(round(min(double(h), 640 / dar) / 2)));
    string vf;
    auto field = v.value("field_order", "unknown");
    if (field != "unknown" && field != "progressive")
        vf = "bwdif=mode=send_frame:deint=interlaced,";
    vf += "scale=" + to_string(w1) + ":" + to_string(h1) +
          ":flags=lanczos,setsar=1,pad=640:" + to_string(h) + ":(ow-iw)/2:(oh-ih)/2,format=yuv420p";
    if (max(readRatio(v.value("avg_frame_rate", "0")), readRatio(v.value("r_frame_rate", "0"))) >
        maxfps + 0.001)
        vf += ",fps=" + to_string(maxfps);
    return vf;
}
inline void convert(const Path &src, const Path &out, const vector<Path> &side, const Media &input,
                    const Options &o, string encoder) {
    auto &s = o.settings;
    bool music = ext(out) == ".mp3", avc = s.at("profile") == "h264";
    Args args = {"-v", "error", "-nostdin", "-n", "-xerror", "-i", src.u8string()};
    auto add = [&](Args a) { args.insert(args.end(), a.begin(), a.end()); };
    auto rate = [&](string key) { return to_string(s.at(key).get<int>()) + "k"; };
    int subCount = 0;
    if (music)
        add({"-map", "0:a:0", "-c:a", "libmp3lame", "-b:a", rate("mp3_bitrate"), "-ar", "44100",
             "-ac", "2"});
    else {
        for (auto &p : side)
            add({"-i", p.u8string()});
        add({"-map",
             "0:" + to_string(input.video.at("index").get<int>()),
             "-map",
             "0:a?",
             "-map_metadata",
             "0",
             "-map_chapters",
             "0",
             "-vf",
             filters(input.video, s.at("max_fps")),
             "-c:v",
             avc ? encoders.at(encoder) : "mpeg4",
             "-bf",
             "0",
             "-g",
             "60",
             "-b:v",
             rate("video_bitrate"),
             "-c:a",
             "aac",
             "-ac",
             "2",
             "-ar",
             "48000",
             "-b:a",
             rate("audio_bitrate")});
        if (avc && encoder == "cpu")
            add({"-preset", "medium", "-refs", "1"});
        if (avc)
            add({"-profile:v", encoder == "amd" ? "constrained_baseline" : "baseline", "-level:v",
                 "3.0", "-maxrate", rate("video_bitrate"), "-bufsize",
                 to_string(2 * s.at("video_bitrate").get<int>()) + "k"});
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
    run(s.at("ffmpeg"), args, s.at("timeout"));
    // The encoder has closed the staged file. Both checks are read-only.
    // Always join before publication, cleanup or a retry on another encoder.
    auto metadata = async(launch::async, [&] { return probe(out, o); });
    run(s.at("ffmpeg"),
        {"-v", "error", "-nostdin", "-xerror", "-i", out.u8string(), "-map", "0:v?", "-map", "0:a?",
         "-f", "null", "-"},
        s.at("timeout"));
    auto result = metadata.get();
    if (result.audio != (music ? 1 : input.audio) || result.subs.size() != size_t(subCount))
        throw runtime_error("Missing output tracks");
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
