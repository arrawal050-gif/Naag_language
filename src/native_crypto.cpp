#include "native_crypto.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif
#elif defined(__APPLE__)
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/evp.h>
#endif

extern "C" {
#include "monocypher.h"
#include "monocypher-ed25519.h"
#include "miniz.h"
}

namespace fs = std::filesystem;

namespace naag {
namespace crypto {

namespace {

constexpr size_t MAX_ARCHIVE_FILES = 500;
constexpr size_t MAX_FILE_BYTES = 10 * 1024 * 1024;
constexpr size_t MAX_TOTAL_BYTES = 32 * 1024 * 1024;

const std::unordered_set<std::string>& excludedDirs() {
    static const std::unordered_set<std::string> s = {
        ".git", ".hg", ".svn", "build", "build_cmake",
        "packages", "naag_packages", "__pycache__", "node_modules", ".vs", ".vscode"
    };
    return s;
}

const std::unordered_set<std::string>& excludedExts() {
    static const std::unordered_set<std::string> s = {
        ".ngc", ".exe", ".dll", ".so", ".dylib", ".o", ".obj", ".a", ".lib", ".pdb"
    };
    return s;
}

const std::unordered_set<std::string>& excludedFiles() {
    static const std::unordered_set<std::string> s = {
        ".env", ".env.local", "credentials.json", "naag-lock.json"
    };
    return s;
}

bool isSymlinkOrReparse(const fs::path& p) {
    std::error_code ec;
    if (fs::is_symlink(p, ec)) return true;
#ifdef _WIN32
    DWORD attrs = GetFileAttributesW(p.wstring().c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) return true;
#endif
    return false;
}

std::string toLowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string toHexLower(const uint8_t* bytes, size_t len) {
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        out.push_back(kHex[(bytes[i] >> 4) & 0xF]);
        out.push_back(kHex[bytes[i] & 0xF]);
    }
    return out;
}

class Sha256Hasher {
public:
    Sha256Hasher() {
#ifdef _WIN32
        if (!NT_SUCCESS(BCryptOpenAlgorithmProvider(&alg_, BCRYPT_SHA256_ALGORITHM, nullptr, 0))) {
            throw std::runtime_error("BCryptOpenAlgorithmProvider(SHA256) failed");
        }
        if (!NT_SUCCESS(BCryptCreateHash(alg_, &hash_, nullptr, 0, nullptr, 0, 0))) {
            BCryptCloseAlgorithmProvider(alg_, 0);
            throw std::runtime_error("BCryptCreateHash(SHA256) failed");
        }
#elif defined(__APPLE__)
        CC_SHA256_Init(&ctx_);
#else
        ctx_ = EVP_MD_CTX_new();
        if (!ctx_ || EVP_DigestInit_ex(ctx_, EVP_sha256(), nullptr) != 1) {
            if (ctx_) EVP_MD_CTX_free(ctx_);
            throw std::runtime_error("EVP_DigestInit_ex(SHA256) failed");
        }
#endif
    }

    ~Sha256Hasher() {
#ifdef _WIN32
        if (hash_) BCryptDestroyHash(hash_);
        if (alg_) BCryptCloseAlgorithmProvider(alg_, 0);
#elif !defined(__APPLE__)
        if (ctx_) EVP_MD_CTX_free(ctx_);
#endif
    }

    Sha256Hasher(const Sha256Hasher&) = delete;
    Sha256Hasher& operator=(const Sha256Hasher&) = delete;

    void update(const uint8_t* data, size_t len) {
        if (len == 0) return;
#ifdef _WIN32
        if (!NT_SUCCESS(BCryptHashData(hash_, const_cast<PUCHAR>(data), static_cast<ULONG>(len), 0))) {
            throw std::runtime_error("BCryptHashData failed");
        }
#elif defined(__APPLE__)
        CC_SHA256_Update(&ctx_, data, static_cast<CC_LONG>(len));
#else
        if (EVP_DigestUpdate(ctx_, data, len) != 1) {
            throw std::runtime_error("EVP_DigestUpdate failed");
        }
#endif
    }

    void update(const std::string& s) {
        update(reinterpret_cast<const uint8_t*>(s.data()), s.size());
    }

    std::array<uint8_t, 32> finish() {
        std::array<uint8_t, 32> out{};
#ifdef _WIN32
        if (!NT_SUCCESS(BCryptFinishHash(hash_, out.data(), static_cast<ULONG>(out.size()), 0))) {
            throw std::runtime_error("BCryptFinishHash failed");
        }
#elif defined(__APPLE__)
        CC_SHA256_Final(out.data(), &ctx_);
#else
        unsigned int outLen = 0;
        if (EVP_DigestFinal_ex(ctx_, out.data(), &outLen) != 1 || outLen != 32) {
            throw std::runtime_error("EVP_DigestFinal_ex failed");
        }
#endif
        return out;
    }

private:
#ifdef _WIN32
    BCRYPT_ALG_HANDLE alg_ = nullptr;
    BCRYPT_HASH_HANDLE hash_ = nullptr;
#elif defined(__APPLE__)
    CC_SHA256_CTX ctx_{};
#else
    EVP_MD_CTX* ctx_ = nullptr;
#endif
};

void fillRandomBytes(uint8_t* buf, size_t len) {
#ifdef _WIN32
    if (!NT_SUCCESS(BCryptGenRandom(nullptr, buf, static_cast<ULONG>(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG))) {
        throw std::runtime_error("BCryptGenRandom failed");
    }
#else
    std::ifstream ur("/dev/urandom", std::ios::binary);
    if (!ur || !ur.read(reinterpret_cast<char*>(buf), static_cast<std::streamsize>(len))) {
        throw std::runtime_error("Failed to read /dev/urandom");
    }
#endif
}

std::string readFileBytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open file: " + p.string());
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Lightweight JSON helpers for .sig.json, keyring.json, and naag-package.json
std::string parseJsonStringAt(const std::string& json, size_t& pos) {
    if (pos >= json.size() || json[pos] != '"') {
        throw std::runtime_error("Expected JSON string");
    }
    ++pos;
    std::string out;
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '"') return out;
        if (c == '\\') {
            if (pos >= json.size()) throw std::runtime_error("Invalid JSON escape");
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
                    if (pos + 4 > json.size()) throw std::runtime_error("Invalid \\u escape");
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

void skipWs(const std::string& json, size_t& pos) {
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) ++pos;
}

std::string findJsonTopString(const std::string& json, const std::string& key) {
    size_t pos = 0;
    int depth = 0;
    while (pos < json.size()) {
        char c = json[pos];
        if (c == '"') {
            std::string s = parseJsonStringAt(json, pos);
            skipWs(json, pos);
            if (depth == 1 && pos < json.size() && json[pos] == ':' && s == key) {
                ++pos;
                skipWs(json, pos);
                if (pos < json.size() && json[pos] == '"') {
                    return parseJsonStringAt(json, pos);
                }
                return "";
            }
            continue;
        }
        if (c == '{' || c == '[') ++depth;
        else if (c == '}' || c == ']') --depth;
        ++pos;
    }
    return "";
}

std::string extractJsonSubObject(const std::string& json, const std::string& key) {
    size_t pos = 0;
    int depth = 0;
    while (pos < json.size()) {
        char c = json[pos];
        if (c == '"') {
            std::string s = parseJsonStringAt(json, pos);
            skipWs(json, pos);
            if (depth == 1 && pos < json.size() && json[pos] == ':' && s == key) {
                ++pos;
                skipWs(json, pos);
                if (pos < json.size() && (json[pos] == '{' || json[pos] == '[')) {
                    char openCh = json[pos];
                    char closeCh = (openCh == '{') ? '}' : ']';
                    size_t start = pos;
                    int d = 0;
                    while (pos < json.size()) {
                        if (json[pos] == '"') {
                            parseJsonStringAt(json, pos);
                            continue;
                        }
                        if (json[pos] == openCh) ++d;
                        else if (json[pos] == closeCh) {
                            --d;
                            if (d == 0) {
                                ++pos;
                                return json.substr(start, pos - start);
                            }
                        }
                        ++pos;
                    }
                }
                return "";
            }
            continue;
        }
        if (c == '{' || c == '[') ++depth;
        else if (c == '}' || c == ']') --depth;
        ++pos;
    }
    return "";
}

std::vector<std::string> parseJsonStringArray(const std::string& arrJson) {
    std::vector<std::string> out;
    size_t pos = 0;
    skipWs(arrJson, pos);
    if (pos >= arrJson.size() || arrJson[pos] != '[') return out;
    ++pos;
    while (pos < arrJson.size()) {
        skipWs(arrJson, pos);
        if (pos < arrJson.size() && arrJson[pos] == ']') break;
        if (pos < arrJson.size() && arrJson[pos] == '"') {
            out.push_back(parseJsonStringAt(arrJson, pos));
        } else {
            ++pos;
        }
        skipWs(arrJson, pos);
        if (pos < arrJson.size() && arrJson[pos] == ',') ++pos;
    }
    return out;
}

std::vector<std::pair<std::string, fs::path>> collectPackageFiles(const fs::path& pkgDir) {
    std::error_code ec;
    fs::path root = fs::weakly_canonical(pkgDir, ec);
    if (ec) root = fs::absolute(pkgDir, ec);
    std::vector<std::pair<std::string, fs::path>> collected;

    std::vector<fs::path> stack{root};
    while (!stack.empty()) {
        fs::path cur = stack.back();
        stack.pop_back();
        std::vector<fs::directory_entry> entries;
        for (const auto& entry : fs::directory_iterator(cur, ec)) {
            entries.push_back(entry);
        }
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
            return a.path().filename().string() < b.path().filename().string();
        });
        for (const auto& entry : entries) {
            fs::path p = entry.path();
            std::string fn = p.filename().string();
            if (isSymlinkOrReparse(p)) continue;
            if (entry.is_directory(ec)) {
                if (excludedDirs().count(fn)) continue;
                stack.push_back(p);
            } else if (entry.is_regular_file(ec)) {
                if (excludedFiles().count(fn)) continue;
                std::string ext = toLowerAscii(p.extension().string());
                if (excludedExts().count(ext)) continue;
                std::string rel = fs::relative(p, root, ec).generic_string();
                if (ec || !isSafeArchiveMember(rel)) continue;
                collected.emplace_back(rel, p);
            }
        }
    }
    std::sort(collected.begin(), collected.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });
    return collected;
}

std::vector<uint8_t> extractPemDer(const std::string& pem, const char* beginHdr, const char* endHdr) {
    size_t b = pem.find(beginHdr);
    size_t e = pem.find(endHdr);
    if (b == std::string::npos || e == std::string::npos || e <= b) {
        throw std::runtime_error("Invalid PEM format");
    }
    std::string body = pem.substr(b + std::strlen(beginHdr), e - (b + std::strlen(beginHdr)));
    return base64Decode(body);
}

std::string wrapPem(const char* beginHdr, const char* endHdr, const std::vector<uint8_t>& der) {
    std::string b64 = base64Encode(der.data(), der.size());
    std::ostringstream out;
    out << beginHdr << "\n";
    for (size_t i = 0; i < b64.size(); i += 64) {
        out << b64.substr(i, 64) << "\n";
    }
    out << endHdr << "\n";
    return out.str();
}

} // namespace

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

std::string base64Encode(const uint8_t* data, size_t len) {
    static const char kTbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < len) v |= static_cast<uint32_t>(data[i + 1]) << 8;
        if (i + 2 < len) v |= static_cast<uint32_t>(data[i + 2]);
        out.push_back(kTbl[(v >> 18) & 0x3F]);
        out.push_back(kTbl[(v >> 12) & 0x3F]);
        out.push_back((i + 1 < len) ? kTbl[(v >> 6) & 0x3F] : '=');
        out.push_back((i + 2 < len) ? kTbl[v & 0x3F] : '=');
    }
    return out;
}

std::vector<uint8_t> base64Decode(const std::string& b64) {
    std::string clean;
    clean.reserve(b64.size());
    for (char c : b64) {
        if (!std::isspace(static_cast<unsigned char>(c))) clean.push_back(c);
    }
    if (clean.size() % 4 != 0) throw std::runtime_error("Invalid base64 length");
    auto val = [](unsigned char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::vector<uint8_t> out;
    out.reserve((clean.size() / 4) * 3);
    for (size_t i = 0; i < clean.size(); i += 4) {
        int a = val(static_cast<unsigned char>(clean[i]));
        int b = val(static_cast<unsigned char>(clean[i + 1]));
        bool p1 = (clean[i + 2] == '=');
        bool p2 = (clean[i + 3] == '=');
        int c = p1 ? 0 : val(static_cast<unsigned char>(clean[i + 2]));
        int d = p2 ? 0 : val(static_cast<unsigned char>(clean[i + 3]));
        if (a < 0 || b < 0 || (!p1 && c < 0) || (!p2 && d < 0) || (p1 && !p2)) {
            throw std::runtime_error("Invalid base64 character");
        }
        uint32_t triple = (static_cast<uint32_t>(a) << 18) | (static_cast<uint32_t>(b) << 12) |
                          (static_cast<uint32_t>(c) << 6) | static_cast<uint32_t>(d);
        out.push_back(static_cast<uint8_t>((triple >> 16) & 0xFF));
        if (!p1) out.push_back(static_cast<uint8_t>((triple >> 8) & 0xFF));
        if (!p2) out.push_back(static_cast<uint8_t>(triple & 0xFF));
    }
    return out;
}

std::string sha256Hex(const uint8_t* data, size_t len) {
    Sha256Hasher h;
    h.update(data, len);
    auto d = h.finish();
    return toHexLower(d.data(), d.size());
}

std::string sha256Bytes(const uint8_t* data, size_t len) {
    return "sha256:" + sha256Hex(data, len);
}

std::string sha256File(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open file for SHA-256: " + path);
    Sha256Hasher h;
    std::array<uint8_t, 65536> buf{};
    while (in) {
        in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        std::streamsize got = in.gcount();
        if (got > 0) h.update(buf.data(), static_cast<size_t>(got));
    }
    auto d = h.finish();
    return "sha256:" + toHexLower(d.data(), d.size());
}

std::string sha256Dir(const std::string& pkgDir) {
    Sha256Hasher h;
    auto files = collectPackageFiles(fs::path(pkgDir));
    for (const auto& [rel, full] : files) {
        std::string data = readFileBytes(full);
        h.update(rel);
        uint8_t nul = 0;
        h.update(&nul, 1);
        h.update(std::to_string(data.size()));
        h.update(&nul, 1);
        h.update(data);
        uint8_t nl = '\n';
        h.update(&nl, 1);
    }
    auto d = h.finish();
    return "sha256:" + toHexLower(d.data(), d.size());
}

std::vector<uint8_t> decodeEd25519PrivateSeedPem(const std::string& pem) {
    static const uint8_t kPkcs8Prefix[] = {
        0x30, 0x2E, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06,
        0x03, 0x2B, 0x65, 0x70, 0x04, 0x22, 0x04, 0x20
    };
    auto der = extractPemDer(pem, "-----BEGIN PRIVATE KEY-----", "-----END PRIVATE KEY-----");
    if (der.size() != sizeof(kPkcs8Prefix) + 32 ||
        std::memcmp(der.data(), kPkcs8Prefix, sizeof(kPkcs8Prefix)) != 0) {
        throw std::runtime_error("Private key is not an Ed25519 PKCS#8 key");
    }
    return std::vector<uint8_t>(der.begin() + sizeof(kPkcs8Prefix), der.end());
}

std::vector<uint8_t> decodeEd25519PublicKeyPem(const std::string& pem) {
    static const uint8_t kSpkiPrefix[] = {
        0x30, 0x2A, 0x30, 0x05, 0x06, 0x03, 0x2B, 0x65, 0x70, 0x03, 0x21, 0x00
    };
    auto der = extractPemDer(pem, "-----BEGIN PUBLIC KEY-----", "-----END PUBLIC KEY-----");
    if (der.size() != sizeof(kSpkiPrefix) + 32 ||
        std::memcmp(der.data(), kSpkiPrefix, sizeof(kSpkiPrefix)) != 0) {
        throw std::runtime_error("Public key is not an Ed25519 SPKI key");
    }
    return std::vector<uint8_t>(der.begin() + sizeof(kSpkiPrefix), der.end());
}

std::string computeKeyIdFromPublicPem(const std::string& pubPem) {
    return "ed25519-" + sha256Hex(reinterpret_cast<const uint8_t*>(pubPem.data()), pubPem.size()).substr(0, 16);
}

KeygenResult generateEd25519Keypair(const std::string& publisherId, const std::string& outDir) {
    fs::create_directories(outDir);
    uint8_t seed[32];
    fillRandomBytes(seed, sizeof(seed));

    uint8_t seedCopy[32];
    std::memcpy(seedCopy, seed, sizeof(seed));
    uint8_t secretKey[64];
    uint8_t publicKey[32];
    crypto_ed25519_key_pair(secretKey, publicKey, seedCopy);

    static const uint8_t kPkcs8Prefix[] = {
        0x30, 0x2E, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06,
        0x03, 0x2B, 0x65, 0x70, 0x04, 0x22, 0x04, 0x20
    };
    std::vector<uint8_t> privDer(kPkcs8Prefix, kPkcs8Prefix + sizeof(kPkcs8Prefix));
    privDer.insert(privDer.end(), seed, seed + 32);
    crypto_wipe(seed, sizeof(seed));
    crypto_wipe(secretKey, sizeof(secretKey));

    static const uint8_t kSpkiPrefix[] = {
        0x30, 0x2A, 0x30, 0x05, 0x06, 0x03, 0x2B, 0x65, 0x70, 0x03, 0x21, 0x00
    };
    std::vector<uint8_t> pubDer(kSpkiPrefix, kSpkiPrefix + sizeof(kSpkiPrefix));
    pubDer.insert(pubDer.end(), publicKey, publicKey + 32);

    std::string privPem = wrapPem("-----BEGIN PRIVATE KEY-----", "-----END PRIVATE KEY-----", privDer);
    std::string pubPem = wrapPem("-----BEGIN PUBLIC KEY-----", "-----END PUBLIC KEY-----", pubDer);
    crypto_wipe(privDer.data(), privDer.size());

    std::string keyId = computeKeyIdFromPublicPem(pubPem);
    fs::path privPath = fs::path(outDir) / (publisherId + ".key");
    fs::path pubPath = fs::path(outDir) / (publisherId + ".pub");

    {
        std::ofstream pf(privPath, std::ios::binary | std::ios::trunc);
        if (!pf) throw std::runtime_error("Cannot write private key: " + privPath.string());
        pf.write(privPem.data(), static_cast<std::streamsize>(privPem.size()));
    }
    {
        std::ofstream pf(pubPath, std::ios::binary | std::ios::trunc);
        if (!pf) throw std::runtime_error("Cannot write public key: " + pubPath.string());
        pf.write(pubPem.data(), static_cast<std::streamsize>(pubPem.size()));
    }

    return {publisherId, keyId, privPath.string(), pubPath.string(), pubPem};
}

std::string canonicalSigningPayload(const std::string& name,
                                    const std::string& version,
                                    const std::string& archiveSha256,
                                    const std::string& publisher,
                                    const std::string& keyId) {
    // Keys strictly sorted: algorithm, archive_sha256, key_id, name, publisher, version
    std::ostringstream ss;
    ss << "{\"algorithm\":\"Ed25519\""
       << ",\"archive_sha256\":\"" << jsonEscape(archiveSha256) << "\""
       << ",\"key_id\":\"" << jsonEscape(keyId) << "\""
       << ",\"name\":\"" << jsonEscape(name) << "\""
       << ",\"publisher\":\"" << jsonEscape(publisher) << "\""
       << ",\"version\":\"" << jsonEscape(version) << "\"}";
    return ss.str();
}

bool isSafeArchiveMember(const std::string& name) {
    if (name.empty() || name.find('\\') != std::string::npos ||
        name[0] == '/' || name.find(':') != std::string::npos) {
        return false;
    }
    if (name == "." || name == "..") return false;
    size_t start = 0;
    while (start <= name.size()) {
        size_t slash = name.find('/', start);
        std::string part = (slash == std::string::npos) ? name.substr(start) : name.substr(start, slash - start);
        if (part.empty() || part == "." || part == "..") return false;
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return true;
}

PackResult packPackage(const std::string& pkgDir, const std::string& outNgpkg) {
    fs::path manifestPath = fs::path(pkgDir) / "naag-package.json";
    if (!fs::is_regular_file(manifestPath)) {
        throw std::runtime_error("Missing naag-package.json in package directory");
    }
    std::string manifestText = readFileBytes(manifestPath);
    std::string name = findJsonTopString(manifestText, "name");
    std::string version = findJsonTopString(manifestText, "version");

    auto files = collectPackageFiles(fs::path(pkgDir));
    if (files.size() > MAX_ARCHIVE_FILES) {
        throw std::runtime_error("Package exceeds max file count (500)");
    }

    mz_zip_archive zip{};
    if (!mz_zip_writer_init_file(&zip, outNgpkg.c_str(), 0)) {
        throw std::runtime_error("Failed to create package archive: " + outNgpkg);
    }

    size_t total = 0;
    bool ok = true;
    std::string errMsg;
    for (const auto& [rel, full] : files) {
        std::error_code ec;
        auto sz = fs::file_size(full, ec);
        if (ec || sz > MAX_FILE_BYTES) {
            errMsg = "File '" + rel + "' exceeds max size (10 MB)";
            ok = false;
            break;
        }
        total += static_cast<size_t>(sz);
        if (total > MAX_TOTAL_BYTES) {
            errMsg = "Package exceeds max uncompressed size (32 MB)";
            ok = false;
            break;
        }
        std::string data = readFileBytes(full);
        if (!mz_zip_writer_add_mem(&zip, rel.c_str(), data.data(), data.size(), MZ_DEFAULT_COMPRESSION)) {
            errMsg = "Failed to add file to archive: " + rel;
            ok = false;
            break;
        }
    }
    if (ok && !mz_zip_writer_finalize_archive(&zip)) {
        errMsg = "Failed to finalize archive";
        ok = false;
    }
    mz_zip_writer_end(&zip);
    if (!ok) {
        std::error_code ec;
        fs::remove(outNgpkg, ec);
        throw std::runtime_error(errMsg);
    }

    return {name, version, sha256File(outNgpkg), sha256Dir(pkgDir), files.size()};
}

void unpackPackage(const std::string& ngpkgPath, const std::string& destDir) {
    if (!fs::is_regular_file(ngpkgPath)) {
        throw std::runtime_error("Archive not found: " + ngpkgPath);
    }

    fs::path destAbs = fs::absolute(fs::path(destDir)).lexically_normal();
    fs::path parent = destAbs.parent_path();
    fs::create_directories(parent);

    uint64_t rnd = 0;
    fillRandomBytes(reinterpret_cast<uint8_t*>(&rnd), sizeof(rnd));
    fs::path stageDir = parent / (".naag_stage_" + toHexLower(reinterpret_cast<uint8_t*>(&rnd), 8));
    fs::create_directories(stageDir);

    mz_zip_archive zip{};
    if (!mz_zip_reader_init_file(&zip, ngpkgPath.c_str(), 0)) {
        std::error_code ec;
        fs::remove_all(stageDir, ec);
        throw std::runtime_error("Invalid or corrupt .ngpkg archive: " + ngpkgPath);
    }

    try {
        mz_uint numFiles = mz_zip_reader_get_num_files(&zip);
        if (numFiles > MAX_ARCHIVE_FILES) {
            throw std::runtime_error("Archive exceeds maximum allowed file count");
        }
        std::unordered_set<std::string> seen;
        size_t totalUncompressed = 0;

        for (mz_uint i = 0; i < numFiles; ++i) {
            mz_zip_archive_file_stat st{};
            if (!mz_zip_reader_file_stat(&zip, i, &st)) {
                throw std::runtime_error("Failed to stat archive entry");
            }
            if (mz_zip_reader_is_file_a_directory(&zip, i)) continue;

            std::string member = st.m_filename;
            if (!isSafeArchiveMember(member)) {
                throw std::runtime_error("Unsafe archive entry path rejected: " + member);
            }
            if (!seen.insert(member).second) {
                throw std::runtime_error("Duplicate archive entry rejected: " + member);
            }
            mz_uint32 mode = (st.m_external_attr >> 16) & 0170000;
            if (mode == 0120000) {
                throw std::runtime_error("Symlink archive entry rejected: " + member);
            }
            if (st.m_uncomp_size > MAX_FILE_BYTES) {
                throw std::runtime_error("Archive entry too large: " + member);
            }
            totalUncompressed += static_cast<size_t>(st.m_uncomp_size);
            if (totalUncompressed > MAX_TOTAL_BYTES) {
                throw std::runtime_error("Archive exceeds maximum total uncompressed size (zip bomb guard)");
            }

            fs::path target = (stageDir / member).lexically_normal();
            std::string stageStr = stageDir.lexically_normal().string();
            std::string targetStr = target.string();
            if (targetStr.rfind(stageStr, 0) != 0) {
                throw std::runtime_error("Archive extraction escape detected: " + member);
            }
            fs::create_directories(target.parent_path());

            size_t outSz = 0;
            void* buf = mz_zip_reader_extract_to_heap(&zip, i, &outSz, 0);
            if (!buf) {
                throw std::runtime_error("Failed to extract archive entry: " + member);
            }
            if (outSz > MAX_FILE_BYTES) {
                mz_free(buf);
                throw std::runtime_error("Actual uncompressed size exceeded limit: " + member);
            }
            std::ofstream dst(target, std::ios::binary | std::ios::trunc);
            if (!dst) {
                mz_free(buf);
                throw std::runtime_error("Failed to write extracted file: " + target.string());
            }
            dst.write(static_cast<const char*>(buf), static_cast<std::streamsize>(outSz));
            mz_free(buf);
        }

        mz_zip_reader_end(&zip);

        if (!fs::is_regular_file(stageDir / "naag-package.json")) {
            throw std::runtime_error("Extracted archive missing naag-package.json");
        }

        std::error_code ec;
        fs::path backupDir = parent / (".naag_bak_" + toHexLower(reinterpret_cast<uint8_t*>(&rnd), 8));
        bool hadDest = fs::exists(destAbs, ec);
        if (hadDest) {
            fs::rename(destAbs, backupDir, ec);
            if (ec) throw std::runtime_error("Failed to backup existing package dir: " + ec.message());
        }
        fs::rename(stageDir, destAbs, ec);
        if (ec) {
            if (hadDest) {
                std::error_code rec;
                fs::rename(backupDir, destAbs, rec);
            }
            throw std::runtime_error("Failed to install extracted package: " + ec.message());
        }
        if (hadDest) {
            fs::remove_all(backupDir, ec);
        }
    } catch (...) {
        mz_zip_reader_end(&zip);
        std::error_code ec;
        fs::remove_all(stageDir, ec);
        throw;
    }
}

SignatureDoc signArchive(const std::string& ngpkgPath,
                         const std::string& privKeyPath,
                         const std::string& publisher,
                         const std::string& keyId,
                         const std::string& outSigPath) {
    mz_zip_archive zip{};
    if (!mz_zip_reader_init_file(&zip, ngpkgPath.c_str(), 0)) {
        throw std::runtime_error("Cannot open .ngpkg for signing: " + ngpkgPath);
    }
    int idx = mz_zip_reader_locate_file(&zip, "naag-package.json", nullptr, 0);
    if (idx < 0) {
        mz_zip_reader_end(&zip);
        throw std::runtime_error("Archive missing naag-package.json");
    }
    size_t sz = 0;
    void* buf = mz_zip_reader_extract_to_heap(&zip, static_cast<mz_uint>(idx), &sz, 0);
    mz_zip_reader_end(&zip);
    if (!buf) throw std::runtime_error("Failed to read naag-package.json from archive");
    std::string manifestText(static_cast<const char*>(buf), sz);
    mz_free(buf);

    std::string name = findJsonTopString(manifestText, "name");
    std::string version = findJsonTopString(manifestText, "version");
    std::string digest = sha256File(ngpkgPath);
    std::string payload = canonicalSigningPayload(name, version, digest, publisher, keyId);

    std::string pem = readFileBytes(fs::path(privKeyPath));
    auto seed = decodeEd25519PrivateSeedPem(pem);
    uint8_t secretKey[64];
    uint8_t publicKey[32];
    uint8_t seedCopy[32];
    std::memcpy(seedCopy, seed.data(), 32);
    crypto_ed25519_key_pair(secretKey, publicKey, seedCopy);

    uint8_t sig[64];
    crypto_ed25519_sign(sig, secretKey,
                        reinterpret_cast<const uint8_t*>(payload.data()), payload.size());
    crypto_wipe(secretKey, sizeof(secretKey));
    crypto_wipe(seed.data(), seed.size());

    SignatureDoc doc;
    doc.name = name;
    doc.version = version;
    doc.archiveSha256 = digest;
    doc.publisher = publisher;
    doc.keyId = keyId;
    doc.algorithm = "Ed25519";
    doc.signatureB64 = base64Encode(sig, sizeof(sig));

    if (!outSigPath.empty()) {
        std::ostringstream js;
        js << "{\n"
           << "  \"name\": \"" << jsonEscape(doc.name) << "\",\n"
           << "  \"version\": \"" << jsonEscape(doc.version) << "\",\n"
           << "  \"archive_sha256\": \"" << jsonEscape(doc.archiveSha256) << "\",\n"
           << "  \"publisher\": \"" << jsonEscape(doc.publisher) << "\",\n"
           << "  \"key_id\": \"" << jsonEscape(doc.keyId) << "\",\n"
           << "  \"algorithm\": \"Ed25519\",\n"
           << "  \"signature\": \"" << jsonEscape(doc.signatureB64) << "\"\n"
           << "}\n";
        std::ofstream out(outSigPath, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("Cannot write signature file: " + outSigPath);
        std::string s = js.str();
        out.write(s.data(), static_cast<std::streamsize>(s.size()));
    }
    return doc;
}

VerifyResult verifyArchiveFromJsonStrings(const std::string& ngpkgPath,
                                          const std::string& sigJson,
                                          const std::string& keyringJson) {
    std::string expectedDigest = findJsonTopString(sigJson, "archive_sha256");
    std::string actualDigest = sha256File(ngpkgPath);
    if (actualDigest != expectedDigest) {
        throw std::runtime_error("Archive SHA-256 mismatch: expected " + expectedDigest + ", got " + actualDigest);
    }

    std::string keyId = findJsonTopString(sigJson, "key_id");
    std::string revokedArr = extractJsonSubObject(keyringJson, "revoked_keys");
    for (const auto& rk : parseJsonStringArray(revokedArr)) {
        if (rk == keyId) {
            throw std::runtime_error("Publisher key '" + keyId + "' has been REVOKED");
        }
    }

    std::string keysObj = extractJsonSubObject(keyringJson, "keys");
    std::string keyEntry = extractJsonSubObject(keysObj, keyId);
    if (keyEntry.empty()) {
        throw std::runtime_error("Untrusted or unknown key_id '" + keyId + "'");
    }
    std::string pubPem = findJsonTopString(keyEntry, "public_key_pem");
    auto pubKey = decodeEd25519PublicKeyPem(pubPem);

    std::string name = findJsonTopString(sigJson, "name");
    std::string version = findJsonTopString(sigJson, "version");
    std::string publisher = findJsonTopString(sigJson, "publisher");
    std::string sigB64 = findJsonTopString(sigJson, "signature");
    auto sigBytes = base64Decode(sigB64);
    if (sigBytes.size() != 64) {
        throw std::runtime_error("Invalid Ed25519 signature length");
    }

    std::string payload = canonicalSigningPayload(name, version, actualDigest, publisher, keyId);
    int check = crypto_ed25519_check(sigBytes.data(), pubKey.data(),
                                     reinterpret_cast<const uint8_t*>(payload.data()), payload.size());
    if (check != 0) {
        throw std::runtime_error("Invalid Ed25519 signature");
    }

    return {true, name, version, keyId};
}

} // namespace crypto
} // namespace naag
