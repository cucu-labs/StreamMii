#pragma once
#include "storage.hpp"
#include "smart.hpp"
#include <iomanip>

// Cache input metadata only. Output verification always reads the staged file.
struct InputProbe {
    json before;
    Media media;
    optional<map<int, double>> rates;
    Path cache;
    json key;
    bool cached = false, measured = false;

    void save() const {
        if (cache.empty())
            return;
        try {
            json data = {{"key", key}, {"media", media}};
            if (rates)
                data["rates"] = *rates;
            writeReport(cache, data, true);
        } catch (const exception &) {
            checkCancel(); // Read-only installs can still convert.
        }
    }
};

inline InputProbe inspectInput(const Path &src, const Options &o, const json &tool) {
    checkCancel();
    InputProbe result;
    result.before = stamp(src);
    if (!tool.is_null()) {
        try {
            result.key = {{"version", 1}, {"input", result.before}, {"tool", tool}};
            result.cache = userDirectory() / "ProbeCache" / (recordId(src.u8string()) + ".json");
            if (!linked(result.cache) && fs::is_regular_file(result.cache)) {
                auto data = json::parse(ifstream(result.cache));
                if (data.at("key") == result.key) {
                    result.media = data.at("media").get<Media>();
                    if (data.contains("rates"))
                        result.rates = data.at("rates").get<map<int, double>>();
                    result.cached = true;
                    return result;
                }
            }
        } catch (const exception &) {
            checkCancel();
        }
    }
    result.media = probe(src, o);
    return result;
}

inline string sizeLabel(double bytes) {
    static const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    size_t i = 0;
    while (bytes >= 1024 && i < 4) {
        bytes /= 1024;
        ++i;
    }
    ostringstream out;
    out << fixed << setprecision(i ? 2 : 0) << bytes << " " << units[i];
    return out.str();
}

inline string compatibility(const Path &src, const Media &m, const StreamPlan &plan,
                            const vector<Path> &side, const Options &o) {
    bool music = audioExt.count(ext(src)) != 0;
    if (!music && !plan.video)
        return "VIDEO";
    if (count(plan.audio.begin(), plan.audio.end(), false))
        return "AUDIO";
    if (music)
        return ext(src) == ".mp3" && m.container == "mp3" ? "OK" : "COPY";
    if (ext(src) != ".mkv" || m.container.find("matroska") == string::npos ||
        any_of(side.begin(), side.end(), [](const Path &file) { return ext(file) != ".srt"; }) ||
        (!m.subs.empty() && o.settings.at("subtitles") == "none"))
        return "COPY";
    for (const auto &sub : m.subs)
        if (sub != "subrip" && sub != "hdmv_pgs_subtitle" && sub != "dvd_subtitle" &&
            sub != "dvb_subtitle")
            return "COPY";
    return "OK";
}

// Approximate payload plus container overhead. Unmeasured copied tracks use
// their target bitrate. External subtitles are both muxed and saved separately.
inline double estimate(const Path &src, const InputProbe &input, const StreamPlan &plan,
                       const Options &o, double sideBytes) {
    double bytes = input.before.at("size");
    if (o.copyOnly)
        return bytes + sideBytes;
    const auto &m = input.media;
    if (m.duration <= 0 || !isfinite(m.duration))
        return -1;
    auto rate = [&](const json &track, bool copy, string key) {
        double target = 1000 * o.settings.at(key).get<double>();
        if (!copy)
            return target;
        double bps = readRatio(track.value("bit_rate", "0"));
        if (bps <= 0 && track.contains("tags"))
            bps = readRatio(track.at("tags").value("BPS", "0"));
        int i = track.at("index");
        if (bps <= 0 && input.rates && input.rates->count(i))
            bps = input.rates->at(i);
        return bps > 0 ? bps : target;
    };
    bool music = audioExt.count(ext(src)) != 0;
    double bps = music ? 0 : rate(m.video, plan.video, "video_bitrate");
    for (size_t i = 0; i < plan.audio.size(); ++i)
        bps += rate(m.audioTracks.at(i), plan.audio[i], music ? "mp3_bitrate" : "audio_bitrate");
    return ceil(m.duration * bps / 8 * 1.015 + 2 * sideBytes);
}
