#pragma once
#include "library.hpp"
struct Media {
    json video, tags;
    vector<string> subs;
    vector<json> audioTracks;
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
            info.audioTracks.push_back(s);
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
