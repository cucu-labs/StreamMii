#pragma once
#include "jobs.hpp"

inline Path settingsPath() {
    return userDirectory(true) / "StreamMii.json";
}

inline Path mediaRoot() {
#ifdef _WIN32
    PWSTR path = nullptr;
    auto hr = SHGetKnownFolderPath(FOLDERID_Videos, KF_FLAG_DONT_VERIFY, nullptr, &path);
    Path result = SUCCEEDED(hr) ? Path(path) : Path();
    CoTaskMemFree(path);
    if (result.empty())
        throw runtime_error("Cannot locate your Videos folder.");
    return result / "StreamMii";
#elif defined(__APPLE__)
    return homeDirectory() / "Movies/StreamMii";
#else
    return homeDirectory() / "Videos/StreamMii";
#endif
}

inline void savePreferences(const Options &o, bool replace = true) {
    auto input = fs::absolute(o.inputs.front()).lexically_normal();
    auto library = fs::absolute(o.library).lexically_normal();
    if (within(input, library))
        throw runtime_error("Choose a library separate from the input.");
    // Keep the 0.0.7 settings object readable when switching back to stable.
    auto settings = o.settings;
    json extras;
    for (string key : {"jobs", "hwaccel", "check_updates", "crop", "tone_map", "normalize",
                       "language", "sample"}) {
        extras[key] = settings.at(key);
        settings.erase(key);
    }
    writeReport(settingsPath(),
                {{"input", input.u8string()},
                 {"library", library.u8string()},
                 {"settings", settings},
                 {"extras", extras}},
                replace);
}

// Only the menu reads preferences. CLI runs use flags and --config as before.
inline bool loadPreferences(Options &o) {
    const auto prefs = settingsPath();
    const bool migrate = !portable && !fs::exists(prefs);
    const auto source = migrate ? appDir / "StreamMii.json" : prefs;
    if (!fs::exists(source)) {
        auto base = mediaRoot();
        o.inputs = {base / "Incoming"};
        o.library = base / "Library";
        o.settings["encoder"] = "auto";
        return false;
    }
    try {
        auto data = json::parse(ifstream(source));
        config(o, data.at("settings"));
        if (data.contains("extras"))
            config(o, data.at("extras"));
        validate(o);
        auto folder = [&](const char *key, const char *fallback) {
            if (!data.contains(key))
                return mediaRoot() / fallback;
            auto p = fs::u8path(data.at(key).get<string>());
            if (p.empty())
                throw runtime_error("Empty folder path");
            return (source.parent_path() / p).lexically_normal();
        };
        o.inputs = {folder("input", "Incoming")};
        o.library = folder("library", "Library");
    } catch (const exception &e) {
        throw runtime_error("Cannot load " + source.u8string() +
                            ". Fix or rename it and try again. " + e.what());
    }
    if (migrate) {
        try {
            savePreferences(o, false);
        } catch (const exception &e) {
            cerr << "Could not import settings to " << prefs.u8string() << ": " << e.what() << "\n";
        }
    }
    return true;
}
