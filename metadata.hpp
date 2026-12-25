#pragma once
#include "process.hpp"
#ifdef _WIN32
#include <winhttp.h>

struct HttpHandle {
    HINTERNET value;
    ~HttpHandle() {
        if (value)
            WinHttpCloseHandle(value);
    }
};
#else
#include <curl/curl.h>
#endif
inline string urlEncode(const string &text) {
    string encoded;
    const char *hex = "0123456789ABCDEF";
    for (unsigned char c : text) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            strchr("-._~", c))
            encoded += c;
        else {
            encoded += '%';
            encoded += hex[c >> 4];
            encoded += hex[c & 15];
        }
    }
    return encoded;
}
inline json getJson(const string &hostname, const string &url) {
#ifdef _WIN32
    wstring server(hostname.begin(), hostname.end());
    HttpHandle session{
        WinHttpOpen(L"StreamMii/0.0.9", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0)};
    if (!session.value)
        throw runtime_error("Network unavailable");
    WinHttpSetTimeouts(session.value, 4000, 5000, 5000, 6000);
    HttpHandle host{WinHttpConnect(session.value, server.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!host.value)
        throw runtime_error("Network unavailable");
    wstring path(url.begin(), url.end());
    HttpHandle request{WinHttpOpenRequest(host.value, L"GET", path.c_str(), nullptr, nullptr,
                                          nullptr,
                                          WINHTTP_FLAG_SECURE | WINHTTP_FLAG_ESCAPE_DISABLE)};
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS;
    if (!request.value ||
        !WinHttpSetOption(request.value, WINHTTP_OPTION_DISABLE_FEATURE, &disabled,
                          sizeof disabled) ||
        !WinHttpSendRequest(request.value, nullptr, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.value, nullptr))
        throw runtime_error("Connection failed");
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             nullptr, &status, &size, nullptr) ||
        status != 200)
        throw runtime_error("HTTP status " + to_string(status));
    string body;
    char buffer[4096];
    DWORD n;
    for (;;) {
        checkCancel();
        if (!WinHttpReadData(request.value, buffer, sizeof buffer, &n) || body.size() + n > 1048576)
            throw runtime_error("Invalid server response");
        if (!n)
            break;
        body.append(buffer, n);
    }
#else
    static const auto init = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (init != CURLE_OK)
        throw runtime_error("HTTPS unavailable");
    unique_ptr<CURL, decltype(&curl_easy_cleanup)> client(curl_easy_init(), curl_easy_cleanup);
    if (!client)
        throw runtime_error("HTTPS unavailable");
    string body, address = "https://" + hostname + url;
    auto receive = +[](char *bytes, size_t n, size_t count, void *target) -> size_t {
        auto &text = *static_cast<string *>(target);
        if (cancelled || n * count > 1048576 - text.size())
            return 0;
        try {
            text.append(bytes, n * count);
        } catch (...) {
            return 0;
        }
        return n * count;
    };
    auto handle = client.get();
    curl_easy_setopt(handle, CURLOPT_URL, address.c_str());
    curl_easy_setopt(handle, CURLOPT_USERAGENT, "StreamMii/0.0.9");
    curl_easy_setopt(handle, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(handle, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(handle, CURLOPT_WRITEDATA, &body);
    if (curl_easy_perform(handle) != CURLE_OK)
        throw runtime_error("HTTPS request failed");
#endif
    return json::parse(body, nullptr, false);
}

inline void checkUpdates(bool manual) {
    try {
        auto release = getJson("api.github.com", "/repos/cucu-labs/StreamMii/releases/latest");
        const auto tag = release.at("tag_name").get<string>();
        smatch m;
        if (!regex_match(tag, m, regex(R"(v?(\d+)\.(\d+)\.(\d+)(-cpp)?)")))
            throw runtime_error("Unexpected release tag");
        if (vector<int>{stoi(m[1]), stoi(m[2]), stoi(m[3])} > vector<int>{0, 0, 9})
            cout << "StreamMii " << tag
                 << " available at https://github.com/cucu-labs/StreamMii/releases/latest\n";
        else if (manual)
            cout << "No newer release. Latest on GitHub: " << tag << "\n";
    } catch (const exception &e) {
        checkCancel();
        if (manual)
            throw;
        cerr << "Could not check for updates: " << e.what() << "\n";
    }
}
inline json omdbRequest(const string &query) {
#ifdef _WIN32
    char key[256];
    DWORD len = GetEnvironmentVariableA("STREAMMII_OMDB_API_KEY", key, sizeof key);
    if (!len || len >= sizeof key)
#else
    auto key = getenv("STREAMMII_OMDB_API_KEY");
    if (!key || !*key)
#endif
        throw runtime_error("Set STREAMMII_OMDB_API_KEY to enable lookups");
    return getJson("www.omdbapi.com", "/?" + query + "&apikey=" + urlEncode(key));
}
inline void lookup(string &title, string &year, bool movie) {
    static map<string, json> cache;
    static bool unavailable = false;
    if (unavailable)
        return;
    string query = "t=" + urlEncode(title) + "&type=" + (movie ? "movie" : "series");
    if (!year.empty())
        query += "&y=" + year;
    try {
        if (!cache.count(query)) {
            if (cache.size() >= 256)
                cache.clear();
            cache.emplace(query, omdbRequest(query));
        }
        auto &result = cache.at(query);
        if (!result.is_object() || result.value("Response", "") != "True") {
            if (result.is_object() && result.value("Error", "").find("not found") != string::npos)
                return;
            throw runtime_error("OMDb lookup failed. Check your API key and quota");
        }
        string canonical = result.value("Title", "");
        if (!canonical.empty())
            title = canonical;
        auto date = result.value("Year", "").substr(0, 4);
        if (year.empty() && regex_match(date, regex("(19|20)[0-9]{2}")))
            year = date;
    } catch (const exception &e) {
        checkCancel();
        unavailable = true;
        cerr << e.what() << ". Using local names.\n";
    }
}
