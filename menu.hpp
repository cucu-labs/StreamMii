#pragma once
#include "jobs.hpp"
#include <iomanip>

// Use console attributes instead of ANSI escapes on Windows 7.
class MenuScreen {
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
        color(purple);
        cout << R"logo(   _____ __                            __  ____ _
  / ___// /_________  ____ _____ ___  /  |/  (_|_)
  \__ \/ __/ ___/ _ \/ __ `/ __ `__ \/ /|_/ / / /
 ___/ / /_/ /  /  __/ /_/ / / / / / / /  / / / /
/____/\__/_/   \___/\__,_/_/ /_/ /_/_/  /_/_/_/
)logo";
        cout << "  STREAMMII 0.0.6   /   " << label << "\n\n";
    }
    void item(int id, const string &label, int width = 0) const {
        color(purple);
        cout << " " << right << setw(2) << id << " > ";
        color(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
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
static const Args encoderIds = {"amd", "nvidia", "cpu", "intel"};
static const Args encoderNames = {"AMD (AMF)", "NVIDIA (NVENC)", "CPU (libx264)", "Intel (QSV)"};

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
             "MP3: " + s["mp3_bitrate"].dump() + " kbps"});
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
            if (within(fs::absolute(next.inputs.front()).lexically_normal(),
                       fs::absolute(next.library).lexically_normal()))
                throw runtime_error("Choose a library separate from the input.");
            writeReport(appDir / "StreamMii.json",
                        {{"input", next.inputs.front().u8string()},
                         {"library", next.library.u8string()},
                         {"settings", settings}},
                        true);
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
                                 {"Check FFmpeg and test GPU support", "How to use StreamMii"});
        if (!choice)
            return;
        if (choice == 1)
            doctor(o, true);
        else
            cout << "\n  Drag media onto StreamMii.exe or set your folders in Settings.\n"
                    "  Pick a category and preview with 2 before converting with 1.\n"
                    "  Originals are kept. Completed files are skipped automatically.\n"
                    "  Press Ctrl+C to cancel a conversion.\n";
        ask("\n  Press Enter to go back");
    }
}

void categoryMenu(const MenuScreen &screen, Options o, bool remember) {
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
        cout << "\n";
        screen.item(0, "Back");
        int action = screen.choose(5, "2");
        if (!action)
            return;
        try {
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
            if (remember && !o.preview && !fs::exists(appDir / "StreamMii.json") &&
                fs::exists(o.inputs.front()) &&
                !within(fs::absolute(o.inputs.front()).lexically_normal(),
                        fs::absolute(o.library).lexically_normal())) {
                try {
                    writeReport(appDir / "StreamMii.json", {{"input", o.inputs.front().u8string()},
                                                            {"library", o.library.u8string()},
                                                            {"settings", o.settings}});
                } catch (const exception &e) {
                    cerr << "Could not remember folders: " << e.what() << "\n";
                }
            }
            batch(o);
        } catch (const exception &e) {
            checkCancel();
            cerr << e.what() << "\n";
        }
        ask("\n  Press Enter to continue");
    }
}

int menu(Options dropped) {
    MenuScreen screen;
    Options o;
    auto prefs = appDir / "StreamMii.json";
    json data = json::object();
    if (fs::exists(prefs)) {
        data = json::parse(ifstream(prefs));
        config(o, data.at("settings"));
        validate(o);
    }
    o.inputs.push_back(fs::u8path(data.value("input", (appDir / "Incoming").u8string())));
    o.library = fs::u8path(data.value("library", (appDir / "Library").u8string()));
    if (data.empty() || !dropped.inputs.empty()) {
        screen.page("WELCOME");
        cout << "  Media made ready for your Wii.\n\n"
                "  Paste a folder path or press Enter for the default.\n\n";
        if (dropped.inputs.empty())
            o.inputs[0] = folderPrompt("Folder with your media", o.inputs[0]);
        o.library = folderPrompt("Folder for your Wii library", o.library);
    }
    const Args modes = {
        "auto",   "audio", "adult",        "documentaries", "k-drama",  "anime",    "sports",
        "movies", "tv",    "music-videos", "home-videos",   "concerts", "podcasts", "audiobooks"};
    while (true) {
        screen.page("MAIN MENU");
        auto &sources = dropped.inputs.empty() ? o.inputs : dropped.inputs;
        cout << "  Input:   "
             << (sources.size() == 1 ? sources.front().u8string()
                                     : to_string(sources.size()) + " dropped items")
             << "\n  Library: " << o.library.u8string() << "\n  Encoder: " << encoderLabel(o)
             << "   |   Originals: keep\n\n";
        for (int i = 0; i < 7; ++i) {
            screen.item(i + 1, i == 0 ? "Auto (video / audio)" : folder(modes[i]), 25);
            screen.item(i + 10, folder(modes[i + 7]));
        }
        cout << "\n";
        screen.item(8, "Settings", 25);
        screen.item(9, "Tools / Help");
        screen.item(0, "Exit");
        int n = screen.choose(16, "1");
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
            else {
                Options selection = o;
                selection.inputs = sources;
                selection.category = modes.at(n < 8 ? n - 1 : n - 3);
                categoryMenu(screen, selection, dropped.inputs.empty());
            }
        } catch (const exception &e) {
            checkCancel();
            cerr << e.what() << "\n";
            ask("  Press Enter to go back");
        }
    }
}
