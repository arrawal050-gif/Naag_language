#include "native_registry.hpp"
#include "native_crypto.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <wincred.h>
#else
#include <curl/curl.h>
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;

namespace naag {
namespace registry {

namespace {

size_t getMaxResponseBytes() {
    if (const char* env = std::getenv("NAAG_HTTP_MAX_BYTES")) {
        try {
            long long v = std::stoll(env);
            if (v > 0) return static_cast<size_t>(v);
        } catch (...) {}
    }
    return 48ULL * 1024ULL * 1024ULL;
}

int getTimeoutMs() {
    if (const char* env = std::getenv("NAAG_HTTP_TIMEOUT_MS")) {
        try {
            int v = std::stoi(env);
            if (v > 0) return v;
        } catch (...) {}
    }
    return 20000;
}

std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string urlEncode(const std::string& s) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size() * 3);
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0xF]);
            out.push_back(kHex[c & 0xF]);
        }
    }
    return out;
}

struct ParsedUrl {
    std::string scheme;
    std::string host;
    uint16_t port = 0;
    std::string pathAndQuery;
};

ParsedUrl parseUrl(const std::string& url) {
    ParsedUrl u;
    size_t pos = url.find("://");
    if (pos == std::string::npos) throw std::runtime_error("Invalid registry URL: " + url);
    u.scheme = toLower(url.substr(0, pos));
    size_t hostStart = pos + 3;
    size_t pathStart = url.find('/', hostStart);
    std::string authority = (pathStart == std::string::npos)
                                ? url.substr(hostStart)
                                : url.substr(hostStart, pathStart - hostStart);
    u.pathAndQuery = (pathStart == std::string::npos) ? "/" : url.substr(pathStart);

    if (!authority.empty() && authority[0] == '[') {
        size_t close = authority.find(']');
        if (close == std::string::npos) throw std::runtime_error("Invalid IPv6 host in URL");
        u.host = authority.substr(1, close - 1);
        if (close + 1 < authority.size() && authority[close + 1] == ':') {
            u.port = static_cast<uint16_t>(std::stoi(authority.substr(close + 2)));
        }
    } else {
        size_t colon = authority.find(':');
        if (colon != std::string::npos) {
            u.host = authority.substr(0, colon);
            u.port = static_cast<uint16_t>(std::stoi(authority.substr(colon + 1)));
        } else {
            u.host = authority;
        }
    }
    if (u.port == 0) u.port = (u.scheme == "https") ? 443 : 80;
    return u;
}

#ifdef _WIN32
std::wstring toWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
#endif

// --- Lightweight JSON Parser for Registry & Lockfiles ---
std::string parseJsonString(const std::string& json, size_t& pos) {
    if (pos >= json.size() || json[pos] != '"') throw std::runtime_error("Invalid JSON string");
    ++pos;
    std::string out;
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '"') return out;
        if (c == '\\') {
            if (pos >= json.size()) throw std::runtime_error("Truncated JSON escape");
            char e = json[pos++];
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    if (pos + 4 > json.size()) throw std::runtime_error("Invalid JSON \\u escape");
                    unsigned int cp = static_cast<unsigned int>(std::stoul(json.substr(pos, 4), nullptr, 16));
                    pos += 4;
                    if (cp < 0x80) out.push_back(static_cast<char>(cp));
                    else if (cp < 0x800) {
                        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                    } else {
                        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                    }
                    break;
                }
                default: out.push_back(e); break;
            }
        } else {
            out.push_back(c);
        }
    }
    throw std::runtime_error("Unterminated JSON string");
}

void skipWs(const std::string& s, size_t& pos) {
    while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
}

std::string skipJsonValue(const std::string& s, size_t& pos) {
    skipWs(s, pos);
    if (pos >= s.size()) return "";
    size_t start = pos;
    char c = s[pos];
    if (c == '"') {
        parseJsonString(s, pos);
        return s.substr(start, pos - start);
    }
    if (c == '{' || c == '[') {
        char openCh = c;
        char closeCh = (c == '{') ? '}' : ']';
        int d = 0;
        while (pos < s.size()) {
            if (s[pos] == '"') {
                parseJsonString(s, pos);
                continue;
            }
            if (s[pos] == openCh) ++d;
            else if (s[pos] == closeCh) {
                --d;
                if (d == 0) {
                    ++pos;
                    return s.substr(start, pos - start);
                }
            }
            ++pos;
        }
        throw std::runtime_error("Unterminated JSON container");
    }
    while (pos < s.size() && s[pos] != ',' && s[pos] != '}' && s[pos] != ']' &&
           !std::isspace(static_cast<unsigned char>(s[pos]))) {
        ++pos;
    }
    return s.substr(start, pos - start);
}

std::map<std::string, std::string> parseJsonObjectRaw(const std::string& objJson) {
    std::map<std::string, std::string> fields;
    size_t pos = 0;
    skipWs(objJson, pos);
    if (pos >= objJson.size() || objJson[pos] != '{') return fields;
    ++pos;
    while (pos < objJson.size()) {
        skipWs(objJson, pos);
        if (pos < objJson.size() && objJson[pos] == '}') break;
        if (pos >= objJson.size() || objJson[pos] != '"') break;
        std::string k = parseJsonString(objJson, pos);
        skipWs(objJson, pos);
        if (pos < objJson.size() && objJson[pos] == ':') ++pos;
        std::string rawVal = skipJsonValue(objJson, pos);
        fields[k] = rawVal;
        skipWs(objJson, pos);
        if (pos < objJson.size() && objJson[pos] == ',') ++pos;
    }
    return fields;
}

std::vector<std::string> parseJsonArrayRaw(const std::string& arrJson) {
    std::vector<std::string> elems;
    size_t pos = 0;
    skipWs(arrJson, pos);
    if (pos >= arrJson.size() || arrJson[pos] != '[') return elems;
    ++pos;
    while (pos < arrJson.size()) {
        skipWs(arrJson, pos);
        if (pos < arrJson.size() && arrJson[pos] == ']') break;
        elems.push_back(skipJsonValue(arrJson, pos));
        skipWs(arrJson, pos);
        if (pos < arrJson.size() && arrJson[pos] == ',') ++pos;
    }
    return elems;
}

std::string unquoteJsonString(const std::string& raw) {
    std::string t = trim(raw);
    if (t.size() >= 2 && t.front() == '"' && t.back() == '"') {
        size_t pos = 0;
        return parseJsonString(t, pos);
    }
    return "";
}

std::string getFieldString(const std::map<std::string, std::string>& obj, const std::string& key) {
    auto it = obj.find(key);
    if (it == obj.end()) return "";
    return unquoteJsonString(it->second);
}

bool getFieldBool(const std::map<std::string, std::string>& obj, const std::string& key) {
    auto it = obj.find(key);
    if (it == obj.end()) return false;
    return trim(it->second) == "true";
}

fs::path credsFilePath() {
    const char* home = std::getenv("NAAG_HOME");
    if (!home || !home[0]) {
#ifdef _WIN32
        home = std::getenv("USERPROFILE");
#else
        home = std::getenv("HOME");
#endif
    }
    fs::path base = (home && home[0]) ? fs::path(home) : fs::current_path();
    return base / ".naag" / "credentials.json";
}

std::string readText(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return "";
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void writeText(const fs::path& p, const std::string& content) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("Cannot write file: " + p.string());
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

HttpResponse httpRequestOnce(const std::string& method,
                             const std::string& url,
                             const std::string& jsonBody,
                             const std::string& bearerToken) {
    ParsedUrl u = parseUrl(url);
    int timeoutMs = getTimeoutMs();
    size_t maxBytes = getMaxResponseBytes();
    constexpr size_t MAX_HTTP_REQUEST_BYTES = 48ULL * 1024ULL * 1024ULL;
    if (jsonBody.size() > MAX_HTTP_REQUEST_BYTES) {
        throw std::runtime_error("Registry request exceeded max size limit");
    }

#ifdef _WIN32
    HINTERNET hSession = WinHttpOpen(L"NaagStudio-NVM/1.0",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) throw std::runtime_error("WinHttpOpen failed");

    WinHttpSetTimeouts(hSession, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

    HINTERNET hConnect = WinHttpConnect(hSession, toWide(u.host).c_str(), u.port, 0);
    if (!hConnect) {
        DWORD err = GetLastError();
        WinHttpCloseHandle(hSession);
        throw std::runtime_error("Registry connection failed (WinHTTP error " + std::to_string(err) + ")");
    }

    DWORD flags = (u.scheme == "https") ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, toWide(method).c_str(),
                                            toWide(u.pathAndQuery).c_str(),
                                            nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        throw std::runtime_error("WinHttpOpenRequest failed");
    }

    DWORD redirPolicy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirPolicy, sizeof(redirPolicy));

    std::wstring hdrs = L"Accept: application/json\r\n";
    if (!jsonBody.empty()) hdrs += L"Content-Type: application/json\r\n";
    if (!bearerToken.empty()) hdrs += L"Authorization: Bearer " + toWide(bearerToken) + L"\r\n";

    BOOL sent = WinHttpSendRequest(
        hRequest, hdrs.c_str(), static_cast<DWORD>(hdrs.size()),
        jsonBody.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(jsonBody.data()),
        static_cast<DWORD>(jsonBody.size()),
        static_cast<DWORD>(jsonBody.size()), 0);
    if (!sent) {
        DWORD err = GetLastError();
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        if (err == ERROR_WINHTTP_TIMEOUT) {
            throw std::runtime_error("Registry request timed out after " + std::to_string(timeoutMs) + " ms");
        }
        if (err == ERROR_WINHTTP_SECURE_FAILURE) {
            throw std::runtime_error("TLS certificate or hostname verification failed");
        }
        throw std::runtime_error("Failed to connect to registry (WinHTTP error " + std::to_string(err) + ")");
    }

    if (!WinHttpReceiveResponse(hRequest, nullptr)) {
        DWORD err = GetLastError();
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        if (err == ERROR_WINHTTP_TIMEOUT) {
            throw std::runtime_error("Registry response timed out after " + std::to_string(timeoutMs) + " ms");
        }
        throw std::runtime_error("Failed to receive registry response (WinHTTP error " + std::to_string(err) + ")");
    }

    DWORD statusCode = 0;
    DWORD scSize = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &scSize, WINHTTP_NO_HEADER_INDEX);

    std::string body;
    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
        if (body.size() + avail > maxBytes) {
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            throw std::runtime_error("Registry response exceeded max size limit");
        }
        std::vector<char> buf(avail);
        DWORD readBytes = 0;
        if (!WinHttpReadData(hRequest, buf.data(), avail, &readBytes)) break;
        body.append(buf.data(), readBytes);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return {static_cast<int>(statusCode), body};
#else
    std::string bodyBuf;
    struct CurlWriteCtx {
        std::string* out;
        size_t maxBytes;
        bool overflow = false;
    } ctx{&bodyBuf, maxBytes, false};

    CURL* curl = curl_easy_init();
    if (!curl) throw std::runtime_error("curl_easy_init failed");

    struct curl_slist* hdrList = nullptr;
    hdrList = curl_slist_append(hdrList, "Accept: application/json");
    if (!jsonBody.empty()) hdrList = curl_slist_append(hdrList, "Content-Type: application/json");
    std::string authHdr;
    if (!bearerToken.empty()) {
        authHdr = "Authorization: Bearer " + bearerToken;
        hdrList = curl_slist_append(hdrList, authHdr.c_str());
    }

    auto writeCb = +[](char* ptr, size_t size, size_t nmemb, void* userdata) -> size_t {
        auto* c = static_cast<CurlWriteCtx*>(userdata);
        size_t total = size * nmemb;
        if (c->out->size() + total > c->maxBytes) {
            c->overflow = true;
            return 0;
        }
        c->out->append(ptr, total);
        return total;
    };

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrList);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(timeoutMs));
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(timeoutMs));
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    if (u.scheme == "https") {
#ifdef CURLOPT_REDIR_PROTOCOLS_STR
        curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "https");
#elif defined(CURLOPT_REDIR_PROTOCOLS)
        curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTPS);
#endif
    }
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);

    if (method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonBody.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(jsonBody.size()));
    } else if (method != "GET") {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
    }

    CURLcode res = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_slist_free_all(hdrList);
    curl_easy_cleanup(curl);

    if (ctx.overflow) throw std::runtime_error("Registry response exceeded max size limit");
    if (res != CURLE_OK) {
        throw std::runtime_error(std::string("Registry HTTP error: ") + curl_easy_strerror(res));
    }
    return {static_cast<int>(status), bodyBuf};
#endif
}

std::string httpJsonChecked(const std::string& method,
                            const std::string& url,
                            const std::string& jsonBody = "",
                            const std::string& token = "") {
    HttpResponse resp = httpRequest(method, url, jsonBody, token);
    if (resp.statusCode >= 400) {
        std::string msg = resp.body;
        try {
            auto obj = parseJsonObjectRaw(resp.body);
            std::string err = getFieldString(obj, "error");
            if (!err.empty()) msg = err;
        } catch (...) {}
        throw std::runtime_error("Registry HTTP " + std::to_string(resp.statusCode) + ": " + msg);
    }
    return resp.body;
}

} // namespace

std::string getRegistryUrl() {
    const char* env = std::getenv("NAAG_REGISTRY_URL");
    std::string url = (env && env[0]) ? std::string(env) : "https://registry.naag-lang.org";
    while (!url.empty() && url.back() == '/') url.pop_back();

    ParsedUrl u = parseUrl(url);
    if (u.scheme == "http") {
        std::string h = toLower(u.host);
        const char* allow = std::getenv("NAAG_REGISTRY_ALLOW_HTTP");
        bool isLocal = (h == "127.0.0.1" || h == "localhost" || h == "::1");
        if (!isLocal && (!allow || std::string(allow) != "1")) {
            throw std::runtime_error("Insecure HTTP registry rejected; use HTTPS (or 127.0.0.1 for local dev)");
        }
    } else if (u.scheme != "https") {
        throw std::runtime_error("Unsupported registry URL scheme: " + u.scheme);
    }
    return url;
}

HttpResponse httpRequest(const std::string& method,
                         const std::string& url,
                         const std::string& jsonBody,
                         const std::string& bearerToken) {
    try {
        return httpRequestOnce(method, url, jsonBody, bearerToken);
    } catch (const std::exception&) {
        if (method == "GET") {
            return httpRequestOnce(method, url, jsonBody, bearerToken);
        }
        throw;
    }
}

std::string loadAuthToken(const std::string& registryUrl) {
    if (const char* envTok = std::getenv("NAAG_REGISTRY_TOKEN")) {
        std::string t = trim(envTok);
        if (!t.empty()) return t;
    }
#ifdef _WIN32
    const char* naagHome = std::getenv("NAAG_HOME");
    if (!naagHome || !naagHome[0]) {
        std::wstring target = toWide("NAAG_Registry:" + registryUrl);
        PCREDENTIALW cred = nullptr;
        if (CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &cred) && cred) {
            std::string tok;
            if (cred->CredentialBlob && cred->CredentialBlobSize > 0) {
                tok.assign(reinterpret_cast<const char*>(cred->CredentialBlob), cred->CredentialBlobSize);
            }
            CredFree(cred);
            if (!tok.empty()) return tok;
        }
    }
#endif
    fs::path cp = credsFilePath();
    if (fs::is_regular_file(cp)) {
        try {
            auto obj = parseJsonObjectRaw(readText(cp));
            return getFieldString(obj, registryUrl);
        } catch (...) {}
    }
    return "";
}

void saveAuthToken(const std::string& registryUrl, const std::string& token) {
#ifdef _WIN32
    const char* naagHome = std::getenv("NAAG_HOME");
    if (!naagHome || !naagHome[0]) {
        std::wstring target = toWide("NAAG_Registry:" + registryUrl);
        if (token.empty()) {
            CredDeleteW(target.c_str(), CRED_TYPE_GENERIC, 0);
            return;
        }
        CREDENTIALW cred{};
        cred.Type = CRED_TYPE_GENERIC;
        cred.TargetName = const_cast<LPWSTR>(target.c_str());
        cred.CredentialBlobSize = static_cast<DWORD>(token.size());
        cred.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char*>(token.data()));
        cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
        if (CredWriteW(&cred, 0)) return;
    }
#endif
    fs::path cp = credsFilePath();
    std::map<std::string, std::string> rawMap;
    if (fs::is_regular_file(cp)) {
        try {
            rawMap = parseJsonObjectRaw(readText(cp));
        } catch (...) {}
    }
    if (token.empty()) rawMap.erase(registryUrl);
    else rawMap[registryUrl] = "\"" + naag::crypto::jsonEscape(token) + "\"";

    std::ostringstream ss;
    ss << "{\n";
    bool first = true;
    for (const auto& [k, v] : rawMap) {
        if (!first) ss << ",\n";
        first = false;
        ss << "  \"" << naag::crypto::jsonEscape(k) << "\": " << v;
    }
    ss << "\n}\n";
    writeText(cp, ss.str());
#ifndef _WIN32
    chmod(cp.c_str(), 0600);
#endif
}

int cmdLogin(const std::vector<std::string>& args) {
    std::string reg = getRegistryUrl();
    std::string token, user, password;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--token" && i + 1 < args.size()) token = args[++i];
        else if (args[i] == "--user" && i + 1 < args.size()) user = args[++i];
        else if (args[i] == "--password" && i + 1 < args.size()) password = args[++i];
    }
    if (!token.empty()) {
        saveAuthToken(reg, token);
        std::cout << "Saved authentication token for " << reg << ".\n";
        return 0;
    }
    if (user.empty() || password.empty()) {
        throw std::runtime_error("Provide --token OR --user and --password");
    }
    std::string payload = "{\"username\":\"" + naag::crypto::jsonEscape(user) +
                          "\",\"password\":\"" + naag::crypto::jsonEscape(password) + "\"}";
    std::string body = httpJsonChecked("POST", reg + "/api/v1/auth/login", payload);
    auto obj = parseJsonObjectRaw(body);
    std::string tok = getFieldString(obj, "token");
    if (tok.empty()) throw std::runtime_error("Registry did not return a token");
    saveAuthToken(reg, tok);
    std::cout << "Logged in to " << reg << " as '" << user << "'.\n";
    return 0;
}

int cmdLogout() {
    std::string reg = getRegistryUrl();
    std::string tok = loadAuthToken(reg);
    if (!tok.empty()) {
        try {
            httpJsonChecked("POST", reg + "/api/v1/auth/logout", "{}", tok);
        } catch (...) {}
    }
    saveAuthToken(reg, "");
    std::cout << "Logged out from " << reg << ".\n";
    return 0;
}

int cmdSearch(const std::string& query) {
    std::string reg = getRegistryUrl();
    std::string body = httpJsonChecked("GET", reg + "/api/v1/search?q=" + urlEncode(query));
    auto obj = parseJsonObjectRaw(body);
    auto it = obj.find("results");
    if (it == obj.end()) {
        std::cout << "No packages found.\n";
        return 0;
    }
    auto items = parseJsonArrayRaw(it->second);
    if (items.empty()) {
        std::cout << "No packages found.\n";
        return 0;
    }
    for (const auto& itemRaw : items) {
        auto r = parseJsonObjectRaw(itemRaw);
        std::cout << "  " << getFieldString(r, "name") << " (" << getFieldString(r, "latest")
                  << ") - " << getFieldString(r, "description") << "\n";
    }
    return 0;
}

int cmdInfo(const std::string& name) {
    std::string reg = getRegistryUrl();
    std::string body = httpJsonChecked("GET", reg + "/api/v1/packages/" + urlEncode(name));
    std::cout << body << "\n";
    return 0;
}

int cmdInstallRemote(const std::string& projectDir, const std::string& spec) {
    std::string reg = getRegistryUrl();
    std::string name = spec;
    std::string version;
    if (!spec.empty() && spec[0] != '@') {
        size_t at = spec.find('@');
        if (at != std::string::npos) {
            name = spec.substr(0, at);
            version = spec.substr(at + 1);
        }
    } else if (!spec.empty() && spec[0] == '@') {
        size_t at = spec.rfind('@');
        if (at != std::string::npos && at > 0) {
            name = spec.substr(0, at);
            version = spec.substr(at + 1);
        }
    }

    std::string encName = urlEncode(name);
    std::string metaBody = httpJsonChecked("GET", reg + "/api/v1/packages/" + encName);
    auto metaObj = parseJsonObjectRaw(metaBody);
    auto versIt = metaObj.find("versions");
    if (versIt == metaObj.end()) throw std::runtime_error("Package '" + name + "' has no published versions");
    auto versMap = parseJsonObjectRaw(versIt->second);
    if (versMap.empty()) throw std::runtime_error("Package '" + name + "' has no published versions");

    if (version.empty()) {
        version = versMap.rbegin()->first;
    }
    auto vIt = versMap.find(version);
    if (vIt == versMap.end()) {
        throw std::runtime_error("Version '" + version + "' of '" + name + "' not found");
    }
    auto vrec = parseJsonObjectRaw(vIt->second);
    if (getFieldBool(vrec, "deprecated")) {
        std::cerr << "WARNING: " << name << "@" << version << " is deprecated: "
                  << getFieldString(vrec, "deprecation_message") << "\n";
    }

    std::string dlBody = httpJsonChecked("GET", reg + "/api/v1/packages/" + encName + "/" + version + "/download");
    std::string keyringJson = httpJsonChecked("GET", reg + "/api/v1/keys");
    auto dlObj = parseJsonObjectRaw(dlBody);
    std::string archiveB64 = getFieldString(dlObj, "archive_b64");
    auto sigIt = dlObj.find("signature");
    if (archiveB64.empty() || sigIt == dlObj.end()) {
        throw std::runtime_error("Invalid download response from registry");
    }
    std::string sigJson = sigIt->second;
    auto sigFields = parseJsonObjectRaw(sigJson);

    fs::path tmpDir = fs::temp_directory_path() / ("naag_dl_" + naag::crypto::sha256Hex(
        reinterpret_cast<const uint8_t*>(spec.data()), spec.size()).substr(0, 10));
    fs::create_directories(tmpDir);

    try {
        fs::path ngpkgPath = tmpDir / "pkg.ngpkg";
        auto rawZip = naag::crypto::base64Decode(archiveB64);
        {
            std::ofstream zf(ngpkgPath, std::ios::binary | std::ios::trunc);
            if (!zf) throw std::runtime_error("Cannot write temp package archive");
            zf.write(reinterpret_cast<const char*>(rawZip.data()), static_cast<std::streamsize>(rawZip.size()));
        }

        auto vinfo = naag::crypto::verifyArchiveFromJsonStrings(ngpkgPath.string(), sigJson, keyringJson);
        fs::path pkgDest = fs::path(projectDir) / "packages" / name;
        naag::crypto::unpackPackage(ngpkgPath.string(), pkgDest.string());

        // Update naag.json dependencies if present
        fs::path manifestPath = fs::path(projectDir) / "naag.json";
        if (fs::is_regular_file(manifestPath)) {
            auto pj = parseJsonObjectRaw(readText(manifestPath));
            std::map<std::string, std::string> deps;
            if (pj.count("dependencies")) deps = parseJsonObjectRaw(pj["dependencies"]);
            deps[name] = "\"^" + naag::crypto::jsonEscape(version) + "\"";
            std::ostringstream ds;
            ds << "{\n";
            bool f = true;
            for (const auto& [dk, dv] : deps) {
                if (!f) ds << ",\n";
                f = false;
                ds << "    \"" << naag::crypto::jsonEscape(dk) << "\": " << dv;
            }
            ds << "\n  }";
            pj["dependencies"] = ds.str();

            std::ostringstream ms;
            ms << "{\n";
            bool mf = true;
            for (const auto& [mk, mv] : pj) {
                if (!mf) ms << ",\n";
                mf = false;
                ms << "  \"" << naag::crypto::jsonEscape(mk) << "\": " << mv;
            }
            ms << "\n}\n";
            writeText(manifestPath, ms.str());
        }

        // Update naag-lock.json (v2)
        fs::path lockPath = fs::path(projectDir) / "naag-lock.json";
        std::map<std::string, std::string> lockPkgs;
        if (fs::is_regular_file(lockPath)) {
            try {
                auto lj = parseJsonObjectRaw(readText(lockPath));
                if (lj.count("packages")) lockPkgs = parseJsonObjectRaw(lj["packages"]);
            } catch (...) {}
        }

        std::string entry = getFieldString(vrec, "entry");
        if (entry.empty()) entry = "src/main.ng";
        std::string dirIntegrity = naag::crypto::sha256Dir(pkgDest.string());
        std::string arcSha = getFieldString(sigFields, "archive_sha256");
        std::string sigB64 = getFieldString(sigFields, "signature");

        std::ostringstream pe;
        pe << "{\n"
           << "      \"version\": \"" << naag::crypto::jsonEscape(version) << "\",\n"
           << "      \"source\": \"registry:" << naag::crypto::jsonEscape(reg) << "\",\n"
           << "      \"entry\": \"" << naag::crypto::jsonEscape(entry) << "\",\n"
           << "      \"integrity\": \"" << naag::crypto::jsonEscape(dirIntegrity) << "\",\n"
           << "      \"archive_sha256\": \"" << naag::crypto::jsonEscape(arcSha) << "\",\n"
           << "      \"key_id\": \"" << naag::crypto::jsonEscape(vinfo.keyId) << "\",\n"
           << "      \"signature\": \"" << naag::crypto::jsonEscape(sigB64) << "\",\n"
           << "      \"registry\": \"" << naag::crypto::jsonEscape(reg) << "\"\n"
           << "    }";
        lockPkgs[name] = pe.str();

        std::ostringstream ls;
        ls << "{\n"
           << "  \"lockfile_version\": 2,\n"
           << "  \"packages\": {\n";
        bool lf = true;
        for (const auto& [lk, lv] : lockPkgs) {
            if (!lf) ls << ",\n";
            lf = false;
            ls << "    \"" << naag::crypto::jsonEscape(lk) << "\": " << lv;
        }
        ls << "\n  }\n}\n";
        writeText(lockPath, ls.str());

        std::cout << "Installed " << name << "@" << version
                  << " (verified SHA-256 + Ed25519 key " << vinfo.keyId << ").\n";
    } catch (...) {
        std::error_code ec;
        fs::remove_all(tmpDir, ec);
        throw;
    }
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
    return 0;
}

int cmdPublish(const std::string& projectDir, const std::vector<std::string>& extraArgs) {
    std::string reg = getRegistryUrl();
    std::string tok = loadAuthToken(reg);
    if (tok.empty()) {
        throw std::runtime_error("Authentication required. Run 'nvm pkg login' or set NAAG_REGISTRY_TOKEN.");
    }
    std::string privKey = std::getenv("NAAG_PUBLISHER_KEY") ? std::getenv("NAAG_PUBLISHER_KEY") : "";
    std::string publisher = std::getenv("NAAG_PUBLISHER") ? std::getenv("NAAG_PUBLISHER") : "";
    std::string keyId = std::getenv("NAAG_KEY_ID") ? std::getenv("NAAG_KEY_ID") : "";
    for (size_t i = 0; i < extraArgs.size(); ++i) {
        if (extraArgs[i] == "--key" && i + 1 < extraArgs.size()) privKey = extraArgs[++i];
        else if (extraArgs[i] == "--publisher" && i + 1 < extraArgs.size()) publisher = extraArgs[++i];
        else if (extraArgs[i] == "--key-id" && i + 1 < extraArgs.size()) keyId = extraArgs[++i];
    }
    if (privKey.empty() || publisher.empty() || keyId.empty()) {
        throw std::runtime_error("Missing signing credentials (NAAG_PUBLISHER_KEY, NAAG_PUBLISHER, NAAG_KEY_ID)");
    }

    fs::path tmpDir = fs::temp_directory_path() / ("naag_pub_cli_" + publisher);
    fs::create_directories(tmpDir);
    try {
        fs::path ngpkgPath = tmpDir / "pkg.ngpkg";
        naag::crypto::packPackage(projectDir, ngpkgPath.string());
        auto sig = naag::crypto::signArchive(ngpkgPath.string(), privKey, publisher, keyId);
        std::string arcBytes = readText(ngpkgPath);
        std::string arcB64 = naag::crypto::base64Encode(
            reinterpret_cast<const uint8_t*>(arcBytes.data()), arcBytes.size());

        std::ostringstream ps;
        ps << "{"
           << "\"archive_b64\":\"" << naag::crypto::jsonEscape(arcB64) << "\","
           << "\"signature\":{"
           << "\"name\":\"" << naag::crypto::jsonEscape(sig.name) << "\","
           << "\"version\":\"" << naag::crypto::jsonEscape(sig.version) << "\","
           << "\"archive_sha256\":\"" << naag::crypto::jsonEscape(sig.archiveSha256) << "\","
           << "\"publisher\":\"" << naag::crypto::jsonEscape(sig.publisher) << "\","
           << "\"key_id\":\"" << naag::crypto::jsonEscape(sig.keyId) << "\","
           << "\"algorithm\":\"Ed25519\","
           << "\"signature\":\"" << naag::crypto::jsonEscape(sig.signatureB64) << "\""
           << "}"
           << "}";

        std::string resp = httpJsonChecked("POST", reg + "/api/v1/packages/publish", ps.str(), tok);
        auto rObj = parseJsonObjectRaw(resp);
        std::cout << "Published " << getFieldString(rObj, "name") << "@" << getFieldString(rObj, "version")
                  << " (" << getFieldString(rObj, "archive_sha256") << ").\n";
    } catch (...) {
        std::error_code ec;
        fs::remove_all(tmpDir, ec);
        throw;
    }
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
    return 0;
}

int cmdOwner(const std::vector<std::string>& args) {
    if (args.size() < 2) {
        throw std::runtime_error("Usage: nvm pkg owner <list|add|remove> <pkg> [username]");
    }
    std::string reg = getRegistryUrl();
    std::string tok = loadAuthToken(reg);
    if (tok.empty()) throw std::runtime_error("Authentication required.");
    std::string action = args[0];
    std::string pkg = args[1];
    std::string username = (args.size() >= 3) ? args[2] : "";
    std::string payload = "{\"action\":\"" + naag::crypto::jsonEscape(action) +
                          "\",\"username\":\"" + naag::crypto::jsonEscape(username) + "\"}";
    std::string resp = httpJsonChecked("POST", reg + "/api/v1/packages/" + urlEncode(pkg) + "/owner", payload, tok);
    auto rObj = parseJsonObjectRaw(resp);
    std::cout << "Owners for " << pkg << ": ";
    if (rObj.count("owners")) {
        auto owners = parseJsonArrayRaw(rObj["owners"]);
        for (size_t i = 0; i < owners.size(); ++i) {
            if (i > 0) std::cout << ", ";
            std::cout << unquoteJsonString(owners[i]);
        }
    }
    std::cout << "\n";
    return 0;
}

} // namespace registry
} // namespace naag
