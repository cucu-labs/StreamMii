#pragma once
#include "probe.hpp"
#include <charconv>
#include <optional>

struct StreamPlan {
    bool video = false;
    vector<bool> audio;
    bool copies() const { return video || count(audio.begin(), audio.end(), true) > 0; }
    string describe() const {
        string result = video ? "copy video" : "";
        auto n = count(audio.begin(), audio.end(), true);
        if (n)
            result += (result.empty() ? "" : string(", ")) + "copy " + to_string(n) + "/" +
                      to_string(audio.size()) + " audio";
        return result.empty() ? "encode" : result;
    }
};

// MKV often omits per-track bitrates. Accumulate packet sizes and durations
// without decoding or buffering the packet list in memory.
inline map<int, double> packetRates(const Path &src, const Options &o) {
    struct Track {
        double seconds = 0, bytes = 0;
        bool complete = true;
    };
    map<int, Track> tracks;
    string pending;
    auto read = [&](const char *bytes, size_t n) {
        pending.append(bytes, n);
        size_t start = 0, stop;
        while ((stop = pending.find('\n', start)) != string::npos) {
            const char *cursor = pending.data() + start;
            const char *end = pending.data() + stop;
            start = stop + 1;
            auto field = [&](auto &value) {
                auto parsed = from_chars(cursor, end, value);
                if (parsed.ec != errc{} ||
                    (parsed.ptr != end && *parsed.ptr != ',' && *parsed.ptr != '\r'))
                    return false;
                cursor = parsed.ptr + (parsed.ptr != end);
                return true;
            };
            int id = -1;
            double duration = 0;
            uint64_t size = 0;
            if (!field(id))
                continue;
            auto &t = tracks[id];
            // FFprobe emits decimal seconds. Older libc++ only implements
            // integer from_chars. The comma terminates this field.
            char *tail = nullptr;
            duration = strtod(cursor, &tail);
            bool valid = tail > cursor && tail < end && *tail == ',';
            if (valid)
                cursor = tail + 1;
            if (!valid || !field(size) || !isfinite(duration) || duration <= 0)
                t.complete = false;
            else {
                t.seconds += duration;
                t.bytes += static_cast<double>(size);
            }
        }
        pending.erase(0, start);
    };
    run(o.settings.at("ffprobe"),
        {"-v", "error", "-show_entries", "packet=stream_index,duration_time,size", "-of", "csv=p=0",
         src.u8string()},
        o.settings.at("timeout"), read);
    map<int, double> rates;
    for (const auto &[id, t] : tracks)
        if (t.complete && t.seconds > 0)
            rates[id] = 8 * t.bytes / t.seconds;
    return rates;
}

inline StreamPlan planStreams(const Path &src, const Media &input, const Options &o,
                              optional<map<int, double>> &measured) {
    StreamPlan plan;
    bool music = audioExt.count(ext(src));
    plan.audio.resize(music ? 1 : input.audioTracks.size(), false);
    auto &s = o.settings;
    if (!s.at("smart").get<bool>())
        return plan;
    bool scanned = measured.has_value();
    auto withinRate = [&](const json &stream, string setting) {
        double rate = readRatio(stream.value("bit_rate", "0"));
        if (rate <= 0 && stream.contains("tags"))
            rate = readRatio(stream.at("tags").value("BPS", "0"));
        if (rate <= 0) {
            if (!scanned) {
                scanned = true;
                if (!o.quiet)
                    logLine("Checking track bitrates...");
                try {
                    measured = packetRates(src, o);
                } catch (const exception &) {
                    checkCancel();
                    cerr << "Could not measure bitrates. Encoding unconfirmed tracks.\n";
                }
            }
            if (measured) {
                auto it = measured->find(stream.at("index").get<int>());
                if (it != measured->end())
                    rate = it->second;
            }
        }
        // Allow for normal VBR variation and rounding of packet durations.
        constexpr double tolerance = 1.05;
        return rate > 0 && rate <= s.at(setting).get<double>() * 1000 * tolerance;
    };
    if (!music && s.at("profile") == "h264") {
        auto &v = input.video;
        double dar;
        auto fps = readRatio(v.value("avg_frame_rate", "0"));
        auto nominal = readRatio(v.value("r_frame_rate", "0"));
        bool rotated = v.contains("tags") && readRatio(v.at("tags").value("rotate", "0")) != 0;
        if (v.contains("side_data_list"))
            for (const auto &side : v.at("side_data_list"))
                if (side.value("side_data_type", "") == "Display Matrix")
                    rotated = true;
        plan.video = v.value("codec_name", "") == "h264" &&
                     v.value("profile", "").find("Baseline") != string::npos &&
                     v.value("level", 0) > 0 && v.at("level").get<int>() <= 30 &&
                     v.value("has_b_frames", 1) == 0 && v.value("pix_fmt", "") == "yuv420p" &&
                     v.value("field_order", "") == "progressive" && !rotated &&
                     v.value("sample_aspect_ratio", "") == "1:1" && v.value("width", 0) == 640 &&
                     v.value("height", 0) == heightFor(v, dar) && fps > 0 && nominal > 0 &&
                     max(fps, nominal) <= s.at("max_fps").get<double>() + 0.001 &&
                     withinRate(v, "video_bitrate");
    }
    for (size_t i = 0; i < plan.audio.size(); ++i) {
        const auto &track = input.audioTracks.at(i);
        plan.audio[i] = track.value("codec_name", "") == (music ? "mp3" : "aac") &&
                        (music || track.value("profile", "") == "LC") &&
                        track.value("sample_rate", "") == (music ? "44100" : "48000") &&
                        track.value("channels", 0) == 2 &&
                        withinRate(track, music ? "mp3_bitrate" : "audio_bitrate");
    }
    if (s.at("normalize").get<bool>())
        fill(plan.audio.begin(), plan.audio.end(), false);
    if (!music &&
        (s.at("crop").get<bool>() || input.video.value("color_transfer", "") == "smpte2084" ||
         input.video.value("color_transfer", "") == "arib-std-b67"))
        plan.video = false;
    return plan;
}

class EncoderSelection {
    string automatic;
    mutex selectionMutex;

  public:
    void useCPU() {
        lock_guard<mutex> guard(selectionMutex);
        automatic = "cpu";
    }
    string select(const Options &o) {
        lock_guard<mutex> guard(selectionMutex);
        auto &s = o.settings;
        if (s.at("profile") != "h264")
            return "cpu";
        if (s.at("encoder") != "auto")
            return s.at("encoder").get<string>();
        if (!automatic.empty())
            return automatic;
#ifdef __APPLE__
        automatic = "videotoolbox";
#else
        for (string id : {"nvidia", "intel", "amd"}) {
            try {
                run(s.at("ffmpeg"),
                    {"-v",
                     "quiet",
                     "-nostdin",
                     "-f",
                     "lavfi",
                     "-i",
                     "color=size=640x480:rate=30",
                     "-frames:v",
                     "5",
                     "-c:v",
                     encoders.at(id),
                     "-profile:v",
                     id == "amd" ? "constrained_baseline" : "baseline",
                     "-level:v",
                     "3.0",
                     "-bf",
                     "0",
                     "-f",
                     "null",
                     "-"},
                    15);
                automatic = id;
                break;
            } catch (const exception &) {
                checkCancel();
            }
        }
#ifdef __linux__
        if (automatic.empty() && fs::exists("/dev/dri/renderD128"))
            automatic = "vaapi";
#endif
#endif
        if (automatic.empty())
            automatic = "cpu";
        if (!o.quiet)
            logLine("Auto encoder: " + encoders.at(automatic));
        return automatic;
    }
};
