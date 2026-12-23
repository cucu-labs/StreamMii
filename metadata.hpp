#pragma once
#include "process.hpp"
#include <winhttp.h>

struct HttpHandle {
    HINTERNET value;
    ~HttpHandle() {
        if (value)
            WinHttpCloseHandle(value);
    }
};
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
inline json omdbRequest(const string &query) {
    char key[256];
    DWORD len = GetEnvironmentVariableA("STREAMMII_OMDB_API_KEY", key, sizeof key);
    if (!len || len >= sizeof key)
        throw runtime_error("Set STREAMMII_OMDB_API_KEY to enable lookups");
    HttpHandle session{
        WinHttpOpen(L"StreamMii/0.0.7", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0)};
    if (!session.value)
        throw runtime_error("OMDb unavailable");
    WinHttpSetTimeouts(session.value, 4000, 5000, 5000, 6000);
    HttpHandle host{
        WinHttpConnect(session.value, L"www.omdbapi.com", INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!host.value)
        throw runtime_error("OMDb unavailable");
    string url = "/?" + query + "&apikey=" + urlEncode(key);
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
        throw runtime_error("OMDb connection failed");
    string body;
    char buffer[4096];
    DWORD n;
    for (;;) {
        checkCancel();
        if (!WinHttpReadData(request.value, buffer, sizeof buffer, &n) || body.size() + n > 1048576)
            throw runtime_error("Invalid OMDb response");
        if (!n)
            break;
        body.append(buffer, n);
    }
    return json::parse(body, nullptr, false);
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
