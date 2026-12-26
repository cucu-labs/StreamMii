#pragma once
#include "metadata.hpp"
#include "process.hpp"

inline const vector<pair<string, string>> categories = {{"auto", "Auto"},
                                                        {"movies", "Movies"},
                                                        {"tv", "TV Shows"},
                                                        {"audio", "Audio"},
                                                        {"anime", "Anime"},
                                                        {"k-drama", "K-Drama"},
                                                        {"documentaries", "Documentaries"},
                                                        {"sports", "Sports"},
                                                        {"music-videos", "Music Videos"},
                                                        {"home-videos", "Home Videos"},
                                                        {"concerts", "Concerts"},
                                                        {"podcasts", "Podcasts"},
                                                        {"audiobooks", "Audiobooks"},
                                                        {"adult", "Adult"}};
inline const map<string, string> encoders = {{"videotoolbox", "h264_videotoolbox"},
                                             {"vaapi", "h264_vaapi"},
                                             {"cpu", "libx264"},
                                             {"nvidia", "h264_nvenc"},
                                             {"amd", "h264_amf"},
                                             {"intel", "h264_qsv"}};
inline const set<string> audioExt = {".mp3", ".flac", ".wav",  ".aac", ".m4a", ".ogg", ".opus",
                                     ".wma", ".aiff", ".alac", ".m4b", ".ape", ".aif"};
inline const set<string> videoExt = {".mkv",  ".mp4", ".avi", ".mov",  ".wmv", ".flv",
                                     ".webm", ".m4v", ".mpg", ".mpeg", ".ts",  ".m2ts",
                                     ".vob",  ".ogv", ".mts", ".3gp",  ".divx"};
inline const set<string> subExt = {".srt", ".ass", ".ssa", ".vtt"};
struct Options {
    string category = "auto", sport, mode, people, title, year, season;
    vector<Path> inputs;
    Path library, state, report, retryReport;
    vector<Path> priority;
    bool retryOnly = false, inspect = false;
    Path recovery;
    bool watch = false;
    string order = "name";
    bool preview = false, copyOnly = false, force = false, recursive = true, quiet = false;
    json settings = {{"encoder", "cpu"},
                     {"profile", "h264"},
                     {"video_bitrate", 1000},
                     {"audio_bitrate", 128},
                     {"mp3_bitrate", 192},
                     {"max_fps", 30},
                     {"timeout", 0},
                     {"subtitles", "keep"},
                     {"ffmpeg", "ffmpeg"},
                     {"ffprobe", "ffprobe"},
                     {"smart", true},
                     {"online_metadata", false},
                     {"jobs", 1},
                     {"hwaccel", "off"},
                     {"check_updates", false},
                     {"crop", false},
                     {"normalize", false},
                     {"tone_map", false},
                     {"language", ""},
                     {"sample", false}};
};
inline string lower(string s) {
    for (auto &c : s)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    return s;
}
inline string two(int i) {
    return (i < 10 ? "0" : "") + to_string(i);
}
inline string safe(string s) {
    static const regex reserved(R"(^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\..*)?$)", regex::icase);
    for (auto &c : s)
        if ((unsigned char)c < 32 || strchr("<>:\"/\\|?*", c))
            c = '_';
    if (s.size() > 120) {
        size_t n = 120;
        while ((s[n] & 0xc0) == 0x80)
            --n;
        s.resize(n);
    }
    s.erase(0, s.find_first_not_of(" ."));
    s.erase(s.find_last_not_of(" .") + 1);
    if (s.empty())
        return "Unknown";
    if (regex_match(s, reserved))
        s = "_" + s;
    return s;
}
inline string initial(string s) {
    return isalpha((unsigned char)s.front()) ? string(1, (char)toupper(s.front())) : "#";
}
inline string folder(string category) {
    for (auto &p : categories)
        if (p.first == category)
            return p.second;
    throw runtime_error("Unknown category " + category);
}
using PathKey = Path::string_type;
inline PathKey pathKey(const Path &p) {
    auto key = p.native();
#ifdef _WIN32
    CharLowerBuffW(key.data(), (DWORD)key.size());
#endif
    return key;
}
inline bool linked(const Path &p) {
#ifdef _WIN32
    auto attrs = GetFileAttributesW(p.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    return fs::is_symlink(p);
#endif
}
inline bool within(const Path &p, const Path &parent) {
    if (parent.empty())
        return false;
    auto it = p.begin();
    for (const auto &part : parent) {
        if (part.empty())
            continue;
        if (it == p.end() || pathKey(*it) != pathKey(part))
            return false;
        ++it;
    }
    return true;
}
inline string ext(const Path &p) {
    return lower(p.extension().u8string());
}
inline void scan(Path p, const Options &o, map<PathKey, Path> &files) {
    checkCancel();
    if (linked(p) || within(p, o.library) || within(p, o.state))
        return;
    if (fs::is_directory(p)) {
        auto name = lower(p.filename().u8string());
        if (name == ".streammii" || name.rfind(".streammii-", 0) == 0)
            return;
        for (auto &item : fs::directory_iterator(p))
            if (!linked(item.path()) && (o.recursive || !item.is_directory()))
                scan(item.path(), o, files);
        return;
    }
    bool music = o.category == "audio" || o.category == "podcasts" || o.category == "audiobooks";
    if (fs::is_regular_file(p) &&
        (o.category == "auto" ? (audioExt.count(ext(p)) || videoExt.count(ext(p)))
                              : (music ? audioExt : videoExt).count(ext(p)))) {
        files.emplace(pathKey(p), p);
    }
}
// Keep only the most recent folder. Files arrive in path order, and most
// directories contain many more video files than subtitle files.
class SubtitleIndex {
    Path directory;
    fs::file_time_type modified{};
    multimap<string, Path> names;

  public:
    vector<Path> find(const Path &source) {
        auto parent = source.parent_path();
        auto time = fs::last_write_time(parent);
        if (parent != directory || time != modified) {
            multimap<string, Path> next;
            for (const auto &entry : fs::directory_iterator(parent)) {
                checkCancel();
                const auto &p = entry.path();
                if (subExt.count(ext(p)) && fs::is_regular_file(p))
                    next.emplace(lower(p.filename().u8string()), p);
            }
            names.swap(next);
            directory = parent;
            modified = time;
        }
        vector<Path> result;
        auto prefix = lower(source.stem().u8string()) + ".";
        for (auto it = names.lower_bound(prefix);
             it != names.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it) {
            const auto &file = it->second;
            if (!linked(file) && fs::is_regular_file(file))
                result.push_back(file);
        }
        sort(result.begin(), result.end());
        return result;
    }
};
inline string sportGroup(string sport) {
    static const map<string, string> groups = {
        {"Team Sports", "football|basketball|volleyball|rugby|baseball|softball|handball"},
        {"Combat Sports", "boxing|mma|wrestling|karate"},
        {"Winter Sports", "skiing|snowboarding|ice skating|bobsledding"},
        {"Water Sports", "surfing|rowing|kayaking|synchronized swimming"},
        {"Motor Sports", "f1|motogp|nascar|rally"},
        {"Individual Sports",
         "athletics|tennis|golf|pool|swimming|badminton|table tennis|cycling|gymnastics"},
        {"Equestrian", "show jumping|dressage"}};
    for (auto &g : groups)
        if (("|" + g.second + "|").find("|" + lower(sport) + "|") != string::npos)
            return g.first;
    return "Other";
}
inline Path destination(const Path &src, const Options &o, const json &tags) {
    string stem = src.stem().u8string(), cat = o.category, year = o.year, season = o.season,
           episodes;
    bool audio = audioExt.count(ext(src));
    static const regex ep(
        R"((?:^|[ ._-])(?:s(\d{1,2})[ ._-]*e|(\d{1,2})x|ep(?:isode)?[ ._-]*)(\d{1,3})((?:[ ._]*e\d{1,3}|[ ._]*-[ ._]*e?\d{1,3})*)(?![a-z0-9]))",
        regex::icase);
    static const regex fansub(R"( - (\d{1,3})(?:\s|\[|$))");
    static const regex release(
        R"(\b(2160p|1080[pi]|720p|480p|360p|blu.?ray|b[dr]rip|webrip|web[ .-]?dl|hdtv|dvdrip|[xh].?26[45]|hevc|av1|aac|dts|proper|repack)\b)",
        regex::icase);
    smatch m;
    string raw = stem;
    if (regex_search(stem, m, ep)) {
        raw = m.prefix();
        if (season.empty())
            season = m[1].matched ? m[1].str() : m[2].matched ? m[2].str() : "1";
        int last = stoi(m[3]);
        episodes = "E" + two(last);
        string more = m[4];
        static const regex extra(R"((-?)[ ._]*[Ee]?(\d+))");
        for (sregex_iterator it(more.begin(), more.end(), extra), end; it != end; ++it) {
            int n = stoi((*it)[2]);
            if ((*it)[1] == "-") {
                if (n < last)
                    throw runtime_error("Descending episode range");
                while (++last < n)
                    episodes += "E" + two(last);
            }
            episodes += "E" + two(n);
            last = n;
        }
    } else if ((cat == "anime" || cat == "k-drama") && regex_search(stem, m, fansub)) {
        raw = m.prefix();
        episodes = "E" + two(stoi(m[1]));
    }
    if (cat == "auto")
        cat = audio ? "audio" : episodes.empty() ? "movies" : "tv";
    static const regex bracketed(R"(\[[^\]]*\])");
    static const regex separators(R"([._\s]+)");
    static const regex yearPattern(R"(\b((?:19|20)\d{2})\b)");
    raw = regex_replace(raw, bracketed, " ");
    raw = regex_replace(raw, separators, " ");
    if (regex_search(raw, m, yearPattern) &&
        m.prefix().str().find_first_not_of(" (") != string::npos) {
        if (year.empty())
            year = m[1];
        raw = m.prefix().str();
    }
    if (regex_search(raw, m, release))
        raw = m.prefix().str();
    raw.erase(raw.find_last_not_of(" -(") + 1);
    string title = safe(!o.title.empty() ? o.title
                        : raw.empty()    ? src.parent_path().filename().u8string()
                                         : raw);
    if (o.title.empty() && o.settings.at("online_metadata").get<bool>() &&
        (cat == "movies" || cat == "tv" || cat == "anime" || cat == "k-drama")) {
        lookup(title, year, cat == "movies");
        title = safe(title);
    }
    Path dir = o.library / fs::u8path(folder(cat));
    string name = stem;
    auto add = [&](string part) { dir /= fs::u8path(safe(part)); };
    if (audio) {
        map<string, string> tag;
        for (auto &t : tags.items())
            if (t.value().is_string())
                tag[lower(t.key())] = t.value();
        auto first = [&](Args keys, string fallback) {
            for (auto &k : keys)
                if (!tag[k].empty())
                    return tag[k];
            return fallback;
        };
        auto artist = safe(first({"album_artist", "albumartist", "artist"}, "Unknown Artist"));
        add(initial(artist));
        add(artist);
        add(first({"album"}, src.parent_path().filename().u8string()));
        name = o.title.empty() ? first({"title"}, stem) : title;
        static const regex trackNumber(R"(^\d{1,6})");
        if (regex_search(tag["track"], m, trackNumber))
            name = two(stoi(m[0])) + " - " + name;
    } else if (cat == "movies") {
        name = title + (year.empty() ? "" : " (" + year + ")");
        add(initial(title));
        add(name);
    } else if (cat == "tv" || cat == "anime" || cat == "k-drama") {
        season = two(season.empty() ? 1 : stoi(season));
        add(initial(title));
        add(title);
        add("Season " + season);
        if (!episodes.empty())
            name = title + " - S" + season + episodes;
    } else if (cat == "sports") {
        add(sportGroup(o.sport));
        add(o.sport);
    } else if (cat == "adult") {
        if (o.mode.find("lgbt-") == 0)
            add("LGBT");
        if (o.mode == "jav") {
            add("JAV");
            add(stem);
        } else if (o.mode == "hentai") {
            add("Hentai");
            add(initial(title));
            add(title);
        } else {
            bool solo = o.mode.find("solo") != string::npos;
            add(solo ? "Solo" : "Group");
            if (solo)
                add(initial(safe(o.people)));
            add(o.people);
        }
    } else if (cat == "documentaries") {
        add(initial(title));
        add(title);
    } else
        add(o.title.empty() ? src.parent_path().filename().u8string() : title);
    return dir / fs::u8path(safe(name) + (o.copyOnly ? ext(src) : audio ? ".mp3" : ".mkv"));
}
