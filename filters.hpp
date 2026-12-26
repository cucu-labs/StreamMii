#pragma once
#include "probe.hpp"

// Check several points and crop only stable, centered borders.
inline string detectBorders(const Path &src, Media &m, const Options &o) {
    auto &v = m.video;
    int w = v.at("width"), h = v.at("height");
    if (m.duration < 3 || v.contains("side_data_list") ||
        (v.contains("tags") && v.at("tags").contains("rotate")))
        return {};
    vector<int> common(4, 0);
    for (double fraction : {.2, .5, .8}) {
        auto text = run(o.settings.at("ffmpeg"),
                        {"-v", "error", "-nostdin", "-ss", to_string(m.duration * fraction), "-i",
                         src.u8string(), "-map", "0:" + to_string(v.at("index").get<int>()), "-vf",
                         "cropdetect=limit=20:round=2,metadata=mode=print:file=-", "-frames:v",
                         "10", "-f", "null", "-"},
                        o.settings.at("timeout"));
        map<string, int> values;
        istringstream lines(text);
        string line;
        while (getline(lines, line))
            if (line.rfind("lavfi.cropdetect.", 0) == 0 && line.find('=') != string::npos)
                values[line.substr(17, 1)] = stoi(line.substr(line.find('=') + 1));
        vector<int> rect{values["w"], values["h"], values["x"], values["y"]};
        if (common[0] && common != rect)
            return {};
        common = rect;
    }
    int cw = common[0], ch = common[1], x = common[2], y = common[3];
    if (cw < w * .6 || ch < h * .6 || x < 0 || y < 0 || x + cw > w || y + ch > h ||
        abs(w - cw - 2 * x) > 4 || abs(h - ch - 2 * y) > 4 || (cw == w && ch == h))
        return {};
    v["width"] = cw;
    v["height"] = ch;
    return "crop=" + to_string(cw) + ":" + to_string(ch) + ":" + to_string(x) + ":" + to_string(y) +
           ",";
}
inline bool isHDR(const json &video) {
    auto transfer = video.value("color_transfer", "");
    return transfer == "smpte2084" || transfer == "arib-std-b67";
}
inline string videoFilters(const Media &m, const Options &o) {
    string vf = m.video.value("border_filter", "");
    if (isHDR(m.video))
        vf += "zscale=t=linear:npl=100,format=gbrpf32le,zscale=p=bt709,tonemap=tonemap=hable:desat="
              "0,zscale=t=bt709:m=bt709:r=tv,";
    return vf + filters(m.video, o.settings.at("max_fps"));
}