#pragma once
#include "preferences.hpp"
#include <iomanip>

// Use console attributes instead of ANSI escapes on Windows 7.
class MenuScreen {
#ifdef _WIN32
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO original{};
    bool console = GetConsoleScreenBufferInfo(out, &original) != 0;
    WORD purple = FOREGROUND_RED | FOREGROUND_BLUE | FOREGROUND_INTENSITY;
    void color(WORD fg) const {
        if (console) {
            cout.flush();
            SetConsoleTextAttribute(out, (original.wAttributes & 0xf0) | fg);
        }
    }

  public:
    ~MenuScreen() {
        if (console) {
            cout.flush();
            SetConsoleTextAttribute(out, original.wAttributes);
        }
    }
    void page(string label) const {
        // Start on a fresh page without erasing earlier terminal output.
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (console && GetConsoleScreenBufferInfo(out, &info)) {
            auto height = info.srWindow.Bottom - info.srWindow.Top + 1;
            if (info.dwCursorPosition.Y > info.srWindow.Top) {
                cout << string(height, '\n') << flush;
                if (GetConsoleScreenBufferInfo(out, &info))
                    SetConsoleCursorPosition(out, {0, info.srWindow.Top});
            }
        }
#else
    bool console = isatty(STDOUT_FILENO) && !getenv("NO_COLOR");
    int purple = 95;
    void color(int fg) const {
        if (console)
            cout << "\033[" << fg << "m";
    }

  public:
    ~MenuScreen() { color(0); }
    void page(string label) const {
        if (console)
            cout << "\033[2J\033[H";
#endif
        color(purple);
        cout << R"logo(   _____ __                            __  ____ _
  / ___// /_________  ____ _____ ___  /  |/  (_|_)
  \__ \/ __/ ___/ _ \/ __ `/ __ `__ \/ /|_/ / / /
 ___/ / /_/ /  /  __/ /_/ / / / / / / /  / / / /
/____/\__/_/   \___/\__,_/_/ /_/ /_/_/  /_/_/_/
)logo";
        cout << "  STREAMMII 0.0.9   /   " << label << "\n\n";
    }
    void item(int id, const string &label, int width = 0) const {
        color(purple);
        cout << " " << right << setw(2) << id << " > ";
#ifdef _WIN32
        color(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
#else
        color(97);
#endif
        cout << left << setw(width) << label << right;
        color(purple);
        if (!width)
            cout << "\n";
    }
    int choose(int maximum, string fallback = "") const {
        while (true) {
            auto value = ask("  ", fallback);
            if (!value.empty() && value.size() <= 2 &&
                value.find_first_not_of("0123456789") == string::npos && stoi(value) <= maximum)
                return stoi(value);
            cout << "  Choose a number from 0 to " << maximum << ".\n";
        }
    }
    int list(string label, const Args &names, string fallback = "") const {
        page(label);
        int i = 0;
        for (auto &name : names)
            item(++i, name);
        cout << "\n";
        item(0, "Back");
        return choose(i, fallback);
    }
};
static const Args encoderIds = {"amd", "nvidia", "cpu", "intel", "auto"};
static const Args encoderNames = {"AMD (AMF)", "NVIDIA (NVENC)", "CPU (libx264)", "Intel (QSV)",
                                  "Auto (test GPUs, then CPU)"};

string encoderLabel(const Options &o) {
    if (o.settings.at("profile") == "mpeg4")
        return "CPU (MPEG-4)";
    for (size_t i = 0; i < encoderIds.size(); ++i)
        if (o.settings.at("encoder") == encoderIds[i])
            return encoderNames[i];
    return "Unknown";
}

void chooseEncoder(const MenuScreen &screen, Options &o) {
    int n = screen.list("ENCODER", encoderNames);
    if (n)
        o.settings["encoder"] = encoderIds[n - 1];
}

Path folderPrompt(string label, Path current) {
    cout << "  " << label << "\n";
    return fs::u8path(ask(" ", current.u8string()));
}

void settingsMenu(const MenuScreen &screen, Options &o) {
    while (true) {
        auto &s = o.settings;
        int choice = screen.list(
            "SETTINGS",
            {"Input folder: " + o.inputs.front().u8string(), "Wii library: " + o.library.u8string(),
             "Encoder: " + encoderLabel(o),
             string("Video format: ") + (s["profile"] == "h264" ? "H.264" : "MPEG-4"),
             "Subtitles: " + s["subtitles"].get<string>(), "Maximum FPS: " + s["max_fps"].dump(),
             "Video: " + s["video_bitrate"].dump() + " kbps",
             "AAC: " + s["audio_bitrate"].dump() + " kbps",
             "MP3: " + s["mp3_bitrate"].dump() + " kbps",
             string("Smart conversion: ") + (s["smart"].get<bool>() ? "on" : "off"),
             string("OMDb title lookup: ") + (s["online_metadata"].get<bool>() ? "on" : "off"),
             "Simultaneous files: " + s["jobs"].dump(),
             "Hardware decoding: " + s["hwaccel"].get<string>(),
             string("Check GitHub on startup: ") +
                 (s["check_updates"].get<bool>() ? "on" : "off")});
        if (!choice)
            return;
        Options next = o;
        auto &settings = next.settings;
        try {
            switch (choice) {
            case 1:
                next.inputs = {folderPrompt("Input folder", o.inputs.front())};
                break;
            case 2:
                next.library = folderPrompt("Wii library", o.library);
                break;
            case 3:
                chooseEncoder(screen, next);
                break;
            case 4:
                settings["profile"] = s["profile"] == "h264" ? "mpeg4" : "h264";
                break;
            case 5:
                settings["subtitles"] = s["subtitles"] == "keep" ? "none" : "keep";
                break;
            case 10:
                settings["smart"] = !s["smart"].get<bool>();
                break;
            case 11:
                if (!s["online_metadata"].get<bool>()) {
                    cout << "  Send movie and series titles and years to OMDb.\n"
                            "  Set STREAMMII_OMDB_API_KEY before launching.\n";
                    if (lower(ask("  Enable lookups? (y/n)", "n")) != "y")
                        continue;
                }
                settings["online_metadata"] = !s["online_metadata"].get<bool>();
                break;
            case 12:
                settings["jobs"] =
                    number(ask("  Simultaneous files (1-8)", s["jobs"].dump()), 1, 8);
                break;
            case 13: {
                const Args modes{"off", "auto", "cuda", "d3d11va"};
                int mode =
                    screen.list("HARDWARE DECODING", {"Off", "Auto (1080p+ with a GPU encoder)",
                                                      "NVIDIA CUDA", "D3D11VA (Windows)"});
                if (mode)
                    settings["hwaccel"] = modes[mode - 1];
                break;
            }
            case 14:
                settings["check_updates"] = !s["check_updates"].get<bool>();
                break;
            default: {
                const Args keys = {"max_fps", "video_bitrate", "audio_bitrate", "mp3_bitrate"};
                auto key = keys.at(choice - 6);
                auto value = json::parse(
                    ask(choice == 6 ? "  FPS (1-30)" : "  Bitrate (kbps)", s[key].dump()));
                if (!value.is_number())
                    throw runtime_error("Enter a number.");
                settings[key] = value;
            }
            }
            validate(next);
            savePreferences(next);
            o = move(next);
        } catch (const exception &e) {
            checkCancel();
            cerr << e.what() << "\n";
            ask("  Press Enter to go back");
        }
    }
}

void toolsMenu(const MenuScreen &screen, const Options &o) {
    while (true) {
        int choice = screen.list("TOOLS / HELP",
                                 {"Check FFmpeg and test GPU support", "How to use StreamMii",
                                  "Show settings location", "Check GitHub for updates"});
        if (!choice)
            return;
        if (choice == 1)
            doctor(o, true);
        else if (choice == 4)
            checkUpdates(true);
        else if (choice == 3)
            cout << "\n  " << settingsPath().u8string() << "\n"
                 << "  Put an empty StreamMii.portable beside the EXE for portable mode.\n";
        else
            cout << "\n  Pass media paths on launch or set your folders in Settings.\n"
                    "  Pick a category and preview with 2 before converting with 1.\n"
                    "  Originals are kept. Completed files are skipped automatically.\n"
                    "  Press Ctrl+C to cancel a conversion.\n";
        ask("\n  Press Enter to go back");
    }
}

void reorderMenu(const MenuScreen &screen, Options &o) {
    Options scanOptions = o;
    setRoots(scanOptions);
    auto files = fileQueue(scanOptions);
    if (files.empty()) {
        ask("  No files found. Press Enter");
        return;
    }
    size_t start = 0;
    constexpr size_t pageSize = 10;
    while (true) {
        screen.page("BATCH ORDER");
        for (size_t i = start; i < min(start + pageSize, files.size()); ++i)
            cout << setw(4) << i + 1 << " > " << files[i].u8string() << "\n";
        cout << "\n  " << files.size() << " files   |   N/P page   R reverse   0 reset\n"
             << "  Enter two positions to move a file, e.g. 3 1.\n";
        auto command = lower(ask("  Move (Enter to keep this order)"));
        if (command.empty()) {
            o.priority = move(files);
            return;
        }
        if (command == "0") {
            o.priority.clear();
            return;
        }
        if (command == "n") {
            if (start + pageSize < files.size())
                start += pageSize;
            continue;
        }
        if (command == "p") {
            if (start >= pageSize)
                start -= pageSize;
            continue;
        }
        if (command == "r") {
            reverse(files.begin(), files.end());
            start = 0;
            continue;
        }
        istringstream input(command);
        size_t from, to;
        string trailing;
        if (!(input >> from >> to) || input >> trailing || !from || !to ||
            max(from, to) > files.size()) {
            ask("  Invalid positions. Press Enter");
            continue;
        }
        auto file = files[from - 1];
        files.erase(files.begin() + (from - 1));
        files.insert(files.begin() + (to - 1), move(file));
        start = ((to - 1) / pageSize) * pageSize;
    }
}

void categoryMenu(const MenuScreen &screen, Options o) {
    if (o.category == "adult") {
        const Args modes = {"solo", "group", "hentai", "jav", "lgbt-solo", "lgbt-group"};
        int mode =
            screen.list("ADULT", {"Solo", "Group", "Hentai", "JAV", "LGBT solo", "LGBT group"});
        if (!mode)
            return;
        o.mode = modes[mode - 1];
        if (o.mode != "jav" && o.mode != "hentai") {
            o.people = ask("  Creator(s), Enter to go back");
            if (o.people.empty())
                return;
        }
    }
    if (o.category == "sports") {
        screen.page("SPORTS");
        o.sport = ask("  Sport, Enter to go back");
        if (o.sport.empty())
            return;
    }
    vector<Path> failures;
    bool retryCopy = false;
    while (true) {
        screen.page(folder(o.category));
        cout << "  From: "
             << (o.inputs.size() == 1 ? o.inputs.front().u8string()
                                      : to_string(o.inputs.size()) + " dropped items")
             << "\n  To:   " << o.library.u8string() << "\n";
        if (!o.title.empty())
            cout << "  Title: " << o.title << "\n";
        if (!o.year.empty())
            cout << "  Year: " << o.year << "\n";
        if (!o.season.empty())
            cout << "  Season: " << o.season << "\n";
        cout << "\n";
        screen.item(1, "Convert and organize");
        screen.item(2, "Preview conversion");
        screen.item(3, "Organize without converting");
        screen.item(4, "Correct title / year / season");
        screen.item(5, "Preview organization only");
        screen.item(6, o.priority.empty() ? "Reorder batch" : "Reorder batch (custom order)");
        if (!failures.empty())
            screen.item(7, "Retry failed files (" + to_string(failures.size()) + ")");
        cout << "\n";
        screen.item(0, "Back");
        int action = screen.choose(failures.empty() ? 6 : 7, "2");
        if (!action)
            return;
        try {
            if (action == 6) {
                reorderMenu(screen, o);
                continue;
            }
            if (action == 4) {
                auto edited = o;
                cout << "  Leave blank to use the detected value.\n";
                edited.title = ask("  Title");
                edited.year = ask("  Year");
                edited.season = ask("  Season (0 for specials)");
                validate(edited);
                o = move(edited);
                continue;
            }
            o.preview = action == 2 || action == 5;
            o.copyOnly = action == 3 || action == 5;
            validate(o);
            cout << "\n  Scanning your media...\n\n";
            if (o.preview)
                batch(o);
            else {
                Options runOptions = o;
                if (action == 7) {
                    runOptions.retryOnly = true;
                    runOptions.priority = failures;
                    runOptions.copyOnly = retryCopy;
                }
                vector<Path> newFailures;
                batch(runOptions, &newFailures);
                failures = move(newFailures);
                retryCopy = runOptions.copyOnly;
            }
        } catch (const exception &e) {
            checkCancel();
            cerr << e.what() << "\n";
        }
        ask("\n  Press Enter to continue");
    }
}

void scannerMenu(Options o) {
    o.inspect = true;
    vector<Path> needed;
    auto scanOptions = o;
    for (auto &src : o.inputs)
        if (within(fs::absolute(src).lexically_normal(),
                   fs::absolute(o.library).lexically_normal()))
            scanOptions.library.clear();
    batch(scanOptions, nullptr, &needed);
    if (!needed.empty() &&
        lower(ask("\n  Convert only files that need changes? (y/n)", "n")) == "y") {
        if (scanOptions.library.empty())
            o.library = folderPrompt("Choose a separate output folder", {});
        if (o.library.empty())
            return;
        o.inspect = false;
        o.settings["smart"] = true;
        o.inputs = needed;
        batch(o);
    }
    ask("\n  Press Enter to go back");
}

void recoveryMenu(const MenuScreen &screen, const vector<Path> &runs, const Options &defaults) {
    for (const auto &path : runs) {
        screen.page("INTERRUPTED BATCH");
        Options o;
        try {
            o = restoreRun(path, defaults);
        } catch (const exception &e) {
            cerr << e.what() << "\n";
            if (lower(ask("  Forget this queue? (y/n)", "n")) == "y")
                fs::remove(path);
            continue;
        }
        cout << "  " << o.inputs.size() << " files   |   " << folder(o.category)
             << (o.copyOnly ? "   |   Organize only" : "   |   Convert")
             << "\n  First: " << o.inputs.front().u8string()
             << "\n  To:    " << o.library.u8string() << "\n  Completed files will be skipped.\n\n";
        screen.item(1, "Resume this batch");
        screen.item(2, "Forget this queue");
        if (runs.size() > 1)
            screen.item(3, "Next batch");
        screen.item(0, "Back");
        auto action = screen.choose(runs.size() > 1 ? 3 : 2);
        if (!action)
            return;
        if (action == 1) {
            batch(o);
            ask("  Press Enter to go back");
            return;
        }
        if (action == 2 && lower(ask("  Forget this queue? (y/n)", "n")) == "y")
            fs::remove(path);
    }
}

int menu(Options dropped) {
    MenuScreen screen;
    Options o;
    const bool saved = loadPreferences(o);
    bool updateCheck = o.settings.at("check_updates");
    if (!saved || !dropped.inputs.empty()) {
        screen.page("WELCOME");
        cout << "  Paste a folder path or press Enter for the default.\n\n";
        if (dropped.inputs.empty()) {
            auto original = o.inputs.front();
            o.inputs[0] = folderPrompt("Folder with your media", original);
            if (o.inputs.front() == original)
                fs::create_directories(original);
        }
        if (!dropped.inputs.empty()) {
            cout << "  Dropped items:\n";
            for (const auto &path : dropped.inputs)
                cout << "    " << path.u8string() << "\n";
            cout << "\n";
        }
        o.library = folderPrompt("Folder for your Wii library", o.library);
        if (dropped.inputs.empty()) {
            try {
                savePreferences(o, false);
            } catch (const exception &e) {
                cerr << "Could not remember folders: " << e.what() << "\n";
                ask("  Press Enter to continue");
            }
        }
    }
    const Args modes = {
        "auto",   "audio", "adult",        "documentaries", "k-drama",  "anime",    "sports",
        "movies", "tv",    "music-videos", "home-videos",   "concerts", "podcasts", "audiobooks"};
    while (true) {
        auto runs = interruptedRuns();
        screen.page(portable ? "MAIN MENU / PORTABLE" : "MAIN MENU");
        if (updateCheck) {
            checkUpdates(false);
            updateCheck = false;
        }
        auto &sources = dropped.inputs.empty() ? o.inputs : dropped.inputs;
        cout << "  Input:   "
             << (sources.size() == 1 ? sources.front().u8string()
                                     : to_string(sources.size()) + " dropped items")
             << "\n  Library: " << o.library.u8string() << "\n  Encoder: "
             << (o.settings.at("encoder") == "auto" && o.settings.at("profile") == "h264"
                     ? "Auto"
                     : encoderLabel(o))
             << "   |   Jobs: " << o.settings.at("jobs") << "   |   Keep originals\n\n";
        for (int i = 0; i < 7; ++i) {
            screen.item(i + 1, i == 0 ? "Auto (video / audio)" : folder(modes[i]), 25);
            screen.item(i + 10, folder(modes[i + 7]));
        }
        cout << "\n";
        screen.item(17, "Scan for WiiMC", 25);
        screen.item(18, "Watch folders");
        if (!runs.empty())
            screen.item(19, "Resume interrupted batch");
        screen.item(8, "Settings", 25);
        screen.item(9, "Tools / Help");
        screen.item(0, "Exit");
        int n = screen.choose(runs.empty() ? 18 : 19, "1");
        if (!n)
            return 0;
        try {
            if (n == 8) {
                auto previous = o.inputs;
                settingsMenu(screen, o);
                if (o.inputs != previous)
                    dropped.inputs.clear();
            } else if (n == 9)
                toolsMenu(screen, o);
            else if (n == 19)
                recoveryMenu(screen, runs, o);
            else if (n == 17 || n == 18) {
                Options selection = o;
                selection.inputs = sources;
                if (n == 17) {
                    screen.page("WIIMC SCAN");
                    scannerMenu(selection);
                } else if (lower(ask("  Convert existing and new files until Ctrl+C? (y/n)",
                                     "n")) == "y")
                    return watchFolders(selection);
            } else {
                Options selection = o;
                selection.inputs = sources;
                selection.category = modes.at(n < 8 ? n - 1 : n - 3);
                categoryMenu(screen, selection);
            }
        } catch (const exception &e) {
            checkCancel();
            cerr << e.what() << "\n";
            ask("  Press Enter to go back");
        }
    }
}
