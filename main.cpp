#include "jobs.hpp"
#include <fcntl.h>
#include <io.h>

string ask(string prompt, string fallback = "") {
    cout << prompt;
    if (!fallback.empty())
        cout << " [" << fallback << "]";
    cout << "> " << flush;
    string answer;
    if (_isatty(_fileno(stdin))) {
        wchar_t buffer[4096];
        DWORD n = 0;
        if (!ReadConsoleW(GetStdHandle(STD_INPUT_HANDLE), buffer, 4095, &n, nullptr) || !n)
            throw runtime_error("Input closed");
        wstring line(buffer, n);
        line.erase(line.find_last_not_of(L"\r\n") + 1);
        answer = Path(line).u8string();
    } else if (!getline(cin, answer))
        throw runtime_error("Input closed");
    if (answer.size() >= 2 && answer.front() == '"' && answer.back() == '"')
        answer = answer.substr(1, answer.size() - 2);
    return answer.empty() ? fallback : answer;
}
int number(string value, int lo, int hi) {
    if (value.empty() || value.find_first_not_of("0123456789") != string::npos ||
        stoi(value) < lo || stoi(value) > hi)
        throw runtime_error("Expected a number from " + to_string(lo) + " to " + to_string(hi));
    return stoi(value);
}
void validate(const Options &o) {
    auto &s = o.settings;
    folder(o.category);
    if (!encoders.count(s.at("encoder").get<string>()))
        throw runtime_error("Encoder must be cpu, nvidia, intel or amd");
    if (s.at("profile") != "h264" && s.at("profile") != "mpeg4")
        throw runtime_error("Choose h264 or mpeg4");
    if (s.at("subtitles") != "keep" && s.at("subtitles") != "none")
        throw runtime_error("Choose keep or none");
    for (string key : {"video_bitrate", "audio_bitrate", "mp3_bitrate"})
        number(s.at(key).dump(), 1, 50000);
    double fps = s.at("max_fps"), timeout = s.at("timeout");
    if (!(fps >= 1 && fps <= 30 && timeout >= 0 && isfinite(timeout)))
        throw runtime_error("FPS must be 1-30 and timeout nonnegative");
    if (!o.year.empty())
        number(o.year, 1900, 2099);
    if (!o.season.empty())
        number(o.season, 0, 99);
    if (o.category == "sports" && o.sport.empty())
        throw runtime_error("Use --sport NAME");
    if (o.category == "adult" && o.mode != "jav" && o.mode != "hentai") {
        if (o.mode != "solo" && o.mode != "group" && o.mode != "lgbt-solo" &&
            o.mode != "lgbt-group")
            throw runtime_error("Invalid adult mode");
        if (o.people.empty())
            throw runtime_error("Use --creator NAME");
    }
}
void config(Options &o, json data) {
    if (!data.is_object())
        throw runtime_error("Expected JSON object");
    for (auto &item : data.items()) {
        if (!o.settings.contains(item.key()))
            throw runtime_error("Unsupported setting " + item.key());
        o.settings[item.key()] = item.value();
    }
}
int menu(Options o) {
    auto prefs = appDir / "StreamMii.json";
    json data = json::object();
    if (fs::exists(prefs)) {
        data = json::parse(ifstream(prefs));
        config(o, data.at("settings"));
    }
    cout << "StreamMii 0.0.6\n\n";
    bool dropped = !o.inputs.empty();
    if (!dropped)
        o.inputs.push_back(
            fs::u8path(ask("Input", data.value("input", (appDir / "Incoming").u8string()))));
    else
        cout << o.inputs.size() << " dropped item(s)\n";
    o.library = fs::u8path(ask("Library", data.value("library", (appDir / "Library").u8string())));
    for (size_t i = 0; i < categories.size(); ++i)
        cout << i + 1 << ". " << categories[i].second << "\n";
    o.category = categories[number(ask("Category", "1"), 1, (int)categories.size()) - 1].first;
    if (o.category == "sports")
        o.sport = ask("Sport");
    if (o.category == "adult") {
        o.mode = ask("Mode (solo/group/jav/hentai/lgbt-solo/lgbt-group)");
        if (o.mode != "jav" && o.mode != "hentai")
            o.people = ask("Creator(s)");
    }
    cout << "1. Convert\n2. Preview conversion\n3. Copy originals\n4. Preview copy\n5. Settings\n";
    int action = number(ask("Action", "2"), 1, 5);
    if (action == 5) {
        cout
            << "Encoder: cpu / nvidia / intel / amd\nVideo: h264 / mpeg4\nSubtitles: keep / none\n";
        for (string k : {"encoder", "profile", "subtitles"})
            o.settings[k] = ask(k, o.settings[k].get<string>());
        for (string k : {"video_bitrate", "audio_bitrate", "mp3_bitrate", "max_fps"})
            o.settings[k] = json::parse(ask(k, o.settings[k].dump()));
        validate(o);
        writeReport(prefs,
                    {{"input", o.inputs.front().u8string()},
                     {"library", o.library.u8string()},
                     {"settings", o.settings}},
                    true);
        cout << "Settings saved.\n";
        return 0;
    }
    o.preview = action % 2 == 0;
    o.copyOnly = action > 2;
    if (lower(ask("Override title, year or season? (y/n)", "n")) == "y") {
        o.title = ask("Title");
        o.year = ask("Year");
        o.season = ask("Season");
    }
    validate(o);
    if (!o.preview && !dropped) {
        try {
            writeReport(prefs,
                        {{"input", o.inputs.front().u8string()},
                         {"library", o.library.u8string()},
                         {"settings", o.settings}},
                        true);
        } catch (const exception &e) {
            cerr << "Could not remember folders: " << e.what() << "\n";
        }
    }
    return batch(o);
}
void help() {
    cout << R"(StreamMii 0.0.6
StreamMii doctor [--test-gpu] [--config FILE]
StreamMii run INPUT... -o LIBRARY [options]
  --dry-run  --organize-only  --no-recursive  --force  --quiet
  --category NAME  --title NAME  --year YYYY  --season N  --sport NAME
  --adult-mode solo|group|lgbt-solo|lgbt-group|jav|hentai  --creator NAME
  --encoder cpu|amd|intel|nvidia  --profile h264|mpeg4  --subtitles keep|none
  --video-bitrate KBPS  --audio-bitrate KBPS  --mp3-bitrate KBPS
  --max-fps N  --timeout SECONDS  --config FILE  --report FILE  --state-dir DIR
Categories:
)";
    for (auto &c : categories)
        cout << " " << c.first;
    cout << "\n";
}
int cli(Args a) {
    if (a[0] == "--version") {
        cout << "StreamMii 0.0.6\n";
        return 0;
    }
    if (find(a.begin(), a.end(), "--help") != a.end() || a[0] == "-h") {
        help();
        return 0;
    }
    if (a[0] != "run" && a[0] != "doctor")
        throw runtime_error("Use run or doctor");
    Options o;
    bool gpu = false;
    json overrides = json::object();
    for (size_t i = 1; i < a.size(); ++i) {
        string k = a[i];
        auto next = [&]() {
            if (++i == a.size() || a[i].empty())
                throw runtime_error("Missing value for " + k);
            return a[i];
        };
        if (k == "--config")
            config(o, json::parse(ifstream(fs::u8path(next()))));
        else if (k == "--test-gpu" && a[0] == "doctor")
            gpu = true;
        else if (a[0] == "doctor")
            throw runtime_error("Unknown doctor option " + k);
        else if (k == "-o" || k == "--output")
            o.library = fs::u8path(next());
        else if (k == "--report")
            o.report = fs::u8path(next());
        else if (k == "--state-dir")
            o.state = fs::u8path(next());
        else if (k == "--dry-run")
            o.preview = true;
        else if (k == "--organize-only")
            o.copyOnly = true;
        else if (k == "--force")
            o.force = true;
        else if (k == "--quiet")
            o.quiet = true;
        else if (k == "--no-recursive")
            o.recursive = false;
        else if (k == "--category")
            o.category = next();
        else if (k == "--title")
            o.title = next();
        else if (k == "--year")
            o.year = next();
        else if (k == "--season")
            o.season = next();
        else if (k == "--sport")
            o.sport = next();
        else if (k == "--adult-mode")
            o.mode = next();
        else if (k == "--creator") {
            if (!o.people.empty())
                o.people += " + ";
            o.people += next();
        } else if (k == "--encoder" || k == "--profile" || k == "--subtitles")
            overrides[k.substr(2)] = next();
        else if (k == "--max-fps" || k == "--timeout" || k == "--video-bitrate" ||
                 k == "--audio-bitrate" || k == "--mp3-bitrate") {
            replace(k.begin(), k.end(), '-', '_');
            overrides[k.substr(2)] = json::parse(next());
        } else if (k.front() == '-')
            throw runtime_error("Unknown flag " + k);
        else
            o.inputs.push_back(fs::u8path(k));
    }
    config(o, overrides);
    validate(o);
    if (a[0] == "doctor")
        return doctor(o, gpu);
    if (o.inputs.empty() || o.library.empty())
        throw runtime_error("Specify input and --output");
    return batch(o);
}
int wmain(int argc, wchar_t **argv) {
    SetConsoleCtrlHandler(interrupt, TRUE);
    UINT old = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    bool interactive = argc == 1;
    int result = 1;
    try {
        wchar_t path[32768];
        GetModuleFileNameW(nullptr, path, 32768);
        appDir = Path(path).parent_path();
        if (argc > 1 && Path(argv[1]).is_absolute())
            interactive = true;
        if (interactive) {
            Options o;
            for (int i = 1; i < argc; ++i)
                o.inputs.emplace_back(argv[i]);
            result = menu(o);
        } else {
            Args args;
            for (int i = 1; i < argc; ++i)
                args.push_back(Path(argv[i]).u8string());
            result = cli(args);
        }
    } catch (const exception &e) {
        cerr << e.what() << "\n";
    }
    if (interactive && !cancelled && _isatty(_fileno(stdin)))
        try {
            ask("Press Enter to close");
        } catch (...) {
        }
    if (old)
        SetConsoleOutputCP(old);
    return cancelled ? 130 : result;
}
