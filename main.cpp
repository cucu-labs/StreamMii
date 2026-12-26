#include "jobs.hpp"
#include <fcntl.h>
#ifdef _WIN32
#include <io.h>
#endif

string ask(string prompt, string fallback = "") {
    cout << prompt;
    if (!fallback.empty())
        cout << " [" << fallback << "]";
    cout << "> " << flush;
    string answer;
#ifdef _WIN32
    if (_isatty(_fileno(stdin))) {
        wchar_t buffer[4096];
        DWORD n = 0;
        if (!ReadConsoleW(GetStdHandle(STD_INPUT_HANDLE), buffer, 4095, &n, nullptr) || !n)
            throw runtime_error("Input closed");
        wstring line(buffer, n);
        line.erase(line.find_last_not_of(L"\r\n") + 1);
        answer = Path(line).u8string();
    } else
#endif
        if (!getline(cin, answer))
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
    if (s.at("encoder") != "auto" && !encoders.count(s.at("encoder").get<string>()))
        throw runtime_error("Encoder must be auto, cpu, nvidia, intel, amd, vaapi or videotoolbox");
    for (string k :
         {"smart", "online_metadata", "check_updates", "crop", "tone_map", "normalize", "sample"})
        if (!s.at(k).is_boolean())
            throw runtime_error(k + " must be true or false");
    if (s.at("jobs") != "auto")
        number(s.at("jobs").dump(), 1, 8);
    if (!s.at("language").is_string())
        throw runtime_error("Expected audio language code");
    auto decoder = s.at("hwaccel").get<string>();
    if (decoder != "auto" && decoder != "off" && decoder != "cuda" && decoder != "d3d11va")
        throw runtime_error("Choose off, auto, cuda or d3d11va for --hwaccel");
    for (string k : {"ffmpeg", "ffprobe"})
        if (!s.at(k).is_string() || s.at(k) == "")
            throw runtime_error(k + " must name an executable");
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
#include "watch.hpp"
#include "menu.hpp"

void help() {
    cout << R"(StreamMii 0.1.0
StreamMii [--portable] [--settings-path | --check-updates]
StreamMii scan INPUT... [--report FILE]
StreamMii resume
StreamMii watch FOLDER... -o LIBRARY [options]
StreamMii doctor [--test-gpu] [--config FILE]
StreamMii run INPUT... -o LIBRARY [options]
  --crop  --tone-map  --normalize  --language CODE  --sample (first 30 seconds)
  --jobs auto|1..8  --hwaccel off|auto|cuda|d3d11va
  --dry-run  --organize-only  --no-recursive  --force  --quiet
  --category NAME  --title NAME  --year YYYY  --season N  --sport NAME
  --adult-mode solo|group|lgbt-solo|lgbt-group|jav|hentai  --creator NAME
  --smart | --reencode  --online-metadata (uses STREAMMII_OMDB_API_KEY)
  --order name|reverse|smallest|largest  --retry-failed REPORT
  --encoder auto|cpu|amd|intel|nvidia|vaapi|videotoolbox  --profile h264|mpeg4  --subtitles keep|none
  --video-bitrate KBPS  --audio-bitrate KBPS  --mp3-bitrate KBPS
  --max-fps N  --timeout SECONDS  --config FILE  --report FILE  --state-dir DIR
Categories:
)";
    for (auto &c : categories)
        cout << " " << c.first;
    cout << "\n";
}
int cli(Args a) {
    if (a[0] == "--check-updates") {
        checkUpdates(true);
        return 0;
    }
    if (a[0] == "--settings-path") {
        cout << settingsPath().u8string() << "\n";
        return 0;
    }
    if (a[0] == "--version") {
        cout << "StreamMii 0.1.0\n";
        return 0;
    }
    if (find(a.begin(), a.end(), "--help") != a.end() || a[0] == "-h") {
        help();
        return 0;
    }
    Options o;
    if (a[0] == "resume") {
        if (a.size() != 1)
            throw runtime_error("Use resume without arguments");
        auto runs = interruptedRuns();
        if (runs.empty())
            throw runtime_error("No interrupted batches");
        return batch(restoreRun(runs.front(), o));
    }
    o.inspect = a[0] == "scan";
    o.watch = a[0] == "watch";
    if (a[0] != "run" && a[0] != "doctor" && !o.inspect && !o.watch)
        throw runtime_error("Use run, scan, watch, resume or doctor");
    bool gpu = false;
    json overrides = json::object();
    for (size_t i = 1; i < a.size(); ++i) {
        string k = a[i];
        if (k.empty())
            throw runtime_error("Empty command line argument");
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
        else if (k == "--smart" || k == "--reencode")
            overrides["smart"] = k == "--smart";
        else if (k == "--online-metadata")
            overrides["online_metadata"] = true;
        else if (k == "--order")
            o.order = next();
        else if (k == "--retry-failed")
            o.retryReport = fs::u8path(next());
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
        } else if (k == "--encoder" || k == "--hwaccel" || k == "--profile" || k == "--subtitles")
            overrides[k.substr(2)] = next();
        else if (k == "--jobs") {
            string value = next();
            overrides["jobs"] = value == "auto" ? json(value) : json(number(value, 1, 8));
        } else if (k == "--language")
            overrides["language"] = lower(next());
        else if (k == "--crop" || k == "--normalize" || k == "--sample")
            overrides[k.substr(2)] = true;
        else if (k == "--tone-map")
            overrides["tone_map"] = true;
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
    if (o.inspect) {
        if (o.inputs.empty() || o.copyOnly || o.preview || o.force || !o.library.empty() ||
            !o.state.empty() || overrides.value("smart", true) == false)
            throw runtime_error("Use scan INPUT... [--report FILE] without conversion options");
        return batch(o);
    }
    if (o.inputs.empty() || o.library.empty())
        throw runtime_error("Specify input and --output");
    if (o.settings.at("sample").get<bool>()) {
        if (o.watch || o.copyOnly)
            throw runtime_error("Sample requires conversion");
        o.library /= "Samples";
    }
    return o.watch ? watchFolders(o) : batch(o);
}
#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
    if (argc == 2 && !wcscmp(argv[1], L"--version"))
        return cli({"--version"});
    SetConsoleCtrlHandler(interrupt, TRUE);
    UINT old = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    bool terminal = _isatty(_fileno(stdin));
#else
int main(int argc, char **argv) {
    signal(SIGINT, interrupt);
    signal(SIGTERM, interrupt);
    bool terminal = isatty(STDIN_FILENO);
#endif
    bool interactive = argc == 1;
    int result = 1;
    try {
#ifdef _WIN32
        wchar_t path[32768];
        GetModuleFileNameW(nullptr, path, 32768);
        appDir = Path(path).parent_path();
#else
        appDir = programDirectory();
#endif
        portable = fs::is_regular_file(appDir / "StreamMii.portable");
        int first = 1;
        if (argc > 1 && Path(argv[1]) == "--portable") {
            portable = true;
            ++first;
        }
        interactive = first == argc || Path(argv[first]).is_absolute();
        if (interactive) {
            Options o;
            for (int i = first; i < argc; ++i)
                o.inputs.emplace_back(argv[i]);
            result = menu(o);
        } else {
            Args args;
            for (int i = first; i < argc; ++i)
                args.push_back(Path(argv[i]).u8string());
            result = cli(args);
        }
    } catch (const exception &e) {
        cerr << e.what() << "\n";
        if (interactive && !cancelled && terminal) {
            try {
                ask("Press Enter to close");
            } catch (...) {
            }
        }
    }
#ifdef _WIN32
    if (old)
        SetConsoleOutputCP(old);
#endif
    return cancelled ? 130 : result;
}
