#include "pkg.hpp"
#include "stdlib.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <variant>

namespace fs = std::filesystem;

namespace naag {

namespace {

// --- Strict JSON Parser & Serializer ---
struct JsonVal;
using JsonArr = std::vector<JsonVal>;
using JsonObj = std::map<std::string, JsonVal>;
struct JsonVal {
    std::variant<std::nullptr_t, bool, double, std::string, JsonArr, JsonObj> data;
};

class StrictJsonParser {
public:
    explicit StrictJsonParser(const std::string& src) : src_(src) {}

    JsonVal parse() {
        skipWs();
        JsonVal v = parseValue();
        skipWs();
        if (pos_ != src_.size()) {
            throw std::runtime_error("Invalid JSON: unexpected trailing characters.");
        }
        return v;
    }

private:
    const std::string& src_;
    size_t pos_ = 0;

    void skipWs() {
        while (pos_ < src_.size() &&
               (src_[pos_] == ' ' || src_[pos_] == '\t' || src_[pos_] == '\n' || src_[pos_] == '\r')) {
            ++pos_;
        }
    }

    char peek() const { return pos_ < src_.size() ? src_[pos_] : '\0'; }
    char get() {
        if (pos_ >= src_.size()) throw std::runtime_error("Invalid JSON: unexpected end of input.");
        return src_[pos_++];
    }

    JsonVal parseValue() {
        skipWs();
        char c = peek();
        if (c == '{') return parseObject();
        if (c == '[') return parseArray();
        if (c == '"') return JsonVal{parseString()};
        if (c == 't') {
            expectLit("true");
            return JsonVal{true};
        }
        if (c == 'f') {
            expectLit("false");
            return JsonVal{false};
        }
        if (c == 'n') {
            expectLit("null");
            return JsonVal{nullptr};
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return JsonVal{parseNumber()};
        }
        throw std::runtime_error("Invalid JSON: unexpected token.");
    }

    void expectLit(const char* lit) {
        for (const char* p = lit; *p; ++p) {
            if (get() != *p) throw std::runtime_error("Invalid JSON: malformed literal.");
        }
    }

    std::string parseString() {
        if (get() != '"') throw std::runtime_error("Invalid JSON: expected '\"'.");
        std::string out;
        while (pos_ < src_.size()) {
            char c = get();
            if (c == '"') return out;
            if (static_cast<unsigned char>(c) < 0x20) {
                throw std::runtime_error("Invalid JSON: unescaped control character in string.");
            }
            if (c == '\\') {
                char esc = get();
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    default: throw std::runtime_error("Invalid JSON: unsupported escape sequence.");
                }
            } else {
                out.push_back(c);
            }
        }
        throw std::runtime_error("Invalid JSON: unterminated string.");
    }

    double parseNumber() {
        size_t start = pos_;
        if (peek() == '-') ++pos_;
        if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            throw std::runtime_error("Invalid JSON: malformed number.");
        }
        if (src_[pos_] == '0') {
            ++pos_;
        } else {
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        }
        if (pos_ < src_.size() && src_[pos_] == '.') {
            ++pos_;
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                throw std::runtime_error("Invalid JSON: malformed fraction.");
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                throw std::runtime_error("Invalid JSON: malformed exponent.");
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        }
        try {
            return std::stod(src_.substr(start, pos_ - start));
        } catch (...) {
            throw std::runtime_error("Invalid JSON: number out of range.");
        }
    }

    JsonVal parseArray() {
        get(); // '['
        JsonArr arr;
        skipWs();
        if (peek() == ']') {
            get();
            return JsonVal{std::move(arr)};
        }
        while (true) {
            arr.push_back(parseValue());
            skipWs();
            char c = get();
            if (c == ']') break;
            if (c != ',') throw std::runtime_error("Invalid JSON: expected ',' or ']'.");
        }
        return JsonVal{std::move(arr)};
    }

    JsonVal parseObject() {
        get(); // '{'
        JsonObj obj;
        skipWs();
        if (peek() == '}') {
            get();
            return JsonVal{std::move(obj)};
        }
        while (true) {
            skipWs();
            std::string key = parseString();
            if (obj.find(key) != obj.end()) {
                throw std::runtime_error("Invalid JSON: duplicate key '" + key + "'.");
            }
            skipWs();
            if (get() != ':') throw std::runtime_error("Invalid JSON: expected ':'.");
            obj[key] = parseValue();
            skipWs();
            char c = get();
            if (c == '}') break;
            if (c != ',') throw std::runtime_error("Invalid JSON: expected ',' or '}'.");
        }
        return JsonVal{std::move(obj)};
    }
};

std::string jsonEscape(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out.push_back(static_cast<char>(c)); break;
        }
    }
    out.push_back('"');
    return out;
}

std::string readTextFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) throw std::runtime_error("File khul nahi paayi: " + p.string());
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void writeTextFile(const fs::path& p, const std::string& content) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("File likh nahi paayi: " + p.string());
    out << content;
}

std::string requireStringField(const JsonObj& obj, const std::string& key, const std::string& ctx) {
    auto it = obj.find(key);
    if (it == obj.end() || !std::holds_alternative<std::string>(it->second.data)) {
        throw std::runtime_error(ctx + ": required string field '" + key + "' missing or invalid.");
    }
    return std::get<std::string>(it->second.data);
}

std::string optionalStringField(const JsonObj& obj, const std::string& key, const std::string& defVal, const std::string& ctx) {
    auto it = obj.find(key);
    if (it == obj.end()) return defVal;
    if (!std::holds_alternative<std::string>(it->second.data)) {
        throw std::runtime_error(ctx + ": field '" + key + "' must be a string.");
    }
    return std::get<std::string>(it->second.data);
}

std::map<std::string, std::string> optionalStringMap(const JsonObj& obj, const std::string& key, const std::string& ctx) {
    std::map<std::string, std::string> res;
    auto it = obj.find(key);
    if (it == obj.end()) return res;
    if (!std::holds_alternative<JsonObj>(it->second.data)) {
        throw std::runtime_error(ctx + ": field '" + key + "' must be a JSON object.");
    }
    for (const auto& kv : std::get<JsonObj>(it->second.data)) {
        if (!std::holds_alternative<std::string>(kv.second.data)) {
            throw std::runtime_error(ctx + ": '" + key + "." + kv.first + "' must be a string.");
        }
        res[kv.first] = std::get<std::string>(kv.second.data);
    }
    return res;
}

void appendJsonStringMap(std::ostringstream& ss, const std::string& name, const std::map<std::string, std::string>& m, int indent, bool comma) {
    std::string pad(static_cast<size_t>(indent), ' ');
    ss << pad << jsonEscape(name) << ": {";
    if (m.empty()) {
        ss << "}";
    } else {
        ss << "\n";
        size_t i = 0;
        for (const auto& kv : m) {
            ss << pad << "  " << jsonEscape(kv.first) << ": " << jsonEscape(kv.second);
            if (++i < m.size()) ss << ",";
            ss << "\n";
        }
        ss << pad << "}";
    }
    if (comma) ss << ",";
    ss << "\n";
}

uint64_t fnv1a64(const std::string& s, uint64_t seed = 14695981039346656037ULL) {
    uint64_t h = seed;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h;
}

std::string computeDirectoryFingerprint(const fs::path& dir) {
    std::vector<fs::path> files;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(dir, ec); it != fs::recursive_directory_iterator(); ++it) {
        if (ec) break;
        if (it->is_regular_file()) {
            files.push_back(it->path());
        }
    }
    std::sort(files.begin(), files.end());
    uint64_t hash = 14695981039346656037ULL;
    for (const auto& f : files) {
        std::string rel = fs::relative(f, dir, ec).generic_string();
        hash = fnv1a64(rel, hash);
        hash = fnv1a64(readTextFile(f), hash);
    }
    std::ostringstream hex;
    hex << "fnv1a64:" << std::hex << std::setw(16) << std::setfill('0') << hash;
    return hex.str();
}

} // namespace

bool isValidPackageName(const std::string& name) {
    if (name.empty() || name.size() > 100) return false;
    if (name == "." || name == "..") return false;
    if (name[0] == '@') {
        size_t slash = name.find('/');
        if (slash == std::string::npos || slash <= 1 || slash + 1 >= name.size()) return false;
        if (name.find('/', slash + 1) != std::string::npos) return false;
        std::string scope = name.substr(1, slash - 1);
        std::string pkg = name.substr(slash + 1);
        auto checkPart = [](const std::string& p) {
            if (p.empty() || !std::isalnum(static_cast<unsigned char>(p[0]))) return false;
            for (unsigned char c : p) {
                if (!std::isalnum(c) && c != '-' && c != '_') return false;
            }
            return true;
        };
        return checkPart(scope) && checkPart(pkg);
    }
    if (!std::isalnum(static_cast<unsigned char>(name[0]))) return false;
    for (unsigned char c : name) {
        if (!std::isalnum(c) && c != '-' && c != '_') return false;
    }
    if (StdLib::isValidModule(name)) return false;
    return true;
}

bool isValidSemver(const std::string& ver) {
    if (ver.empty()) return false;
    int parts = 0;
    size_t i = 0;
    while (i < ver.size()) {
        size_t start = i;
        while (i < ver.size() && std::isdigit(static_cast<unsigned char>(ver[i]))) ++i;
        if (i == start) return false;
        ++parts;
        if (i < ver.size()) {
            if (ver[i] != '.') return false;
            ++i;
            if (i == ver.size()) return false;
        }
    }
    return parts == 3;
}

bool isSafeRelativePath(const std::string& rel) {
    if (rel.empty()) return false;
    if (rel.find('\0') != std::string::npos) return false;
    fs::path p(rel);
    if (p.is_absolute()) return false;
    if (rel.size() >= 2 && std::isalpha(static_cast<unsigned char>(rel[0])) && rel[1] == ':') return false;
    if (rel[0] == '/' || rel[0] == '\\') return false;
    for (const auto& comp : p) {
        if (comp == "..") return false;
    }
    return true;
}

ProjectManifest loadProjectManifest(const std::string& projectDir) {
    fs::path manifestPath = fs::path(projectDir) / "naag.json";
    if (!fs::exists(manifestPath)) {
        throw std::runtime_error("Project manifest 'naag.json' nahi mila: " + projectDir);
    }
    JsonVal root = StrictJsonParser(readTextFile(manifestPath)).parse();
    if (!std::holds_alternative<JsonObj>(root.data)) {
        throw std::runtime_error("naag.json root must be a JSON object.");
    }
    const auto& obj = std::get<JsonObj>(root.data);
    ProjectManifest m;
    m.name = requireStringField(obj, "name", "naag.json");
    if (!isValidPackageName(m.name)) {
        throw std::runtime_error("naag.json: invalid project name '" + m.name + "'.");
    }
    m.version = requireStringField(obj, "version", "naag.json");
    if (!isValidSemver(m.version)) {
        throw std::runtime_error("naag.json: invalid semver version '" + m.version + "' (expected X.Y.Z).");
    }
    m.entry = optionalStringField(obj, "entry", "src/main.ng", "naag.json");
    if (!isSafeRelativePath(m.entry)) {
        throw std::runtime_error("naag.json: unsafe or invalid entry path '" + m.entry + "'.");
    }
    m.description = optionalStringField(obj, "description", "", "naag.json");
    m.author = optionalStringField(obj, "author", "", "naag.json");
    m.naagVersion = optionalStringField(obj, "naag_version", ">=1.0.0", "naag.json");
    m.dependencies = optionalStringMap(obj, "dependencies", "naag.json");
    m.devDependencies = optionalStringMap(obj, "dev_dependencies", "naag.json");
    m.metadata = optionalStringMap(obj, "metadata", "naag.json");

    for (const auto& kv : m.dependencies) {
        if (!isValidPackageName(kv.first)) {
            throw std::runtime_error("naag.json: invalid dependency name '" + kv.first + "'.");
        }
    }
    for (const auto& kv : m.devDependencies) {
        if (!isValidPackageName(kv.first)) {
            throw std::runtime_error("naag.json: invalid dev_dependency name '" + kv.first + "'.");
        }
        if (m.dependencies.find(kv.first) != m.dependencies.end()) {
            throw std::runtime_error("naag.json: duplicate dependency '" + kv.first + "' in dependencies and dev_dependencies.");
        }
    }
    return m;
}

void saveProjectManifest(const std::string& projectDir, const ProjectManifest& m) {
    std::ostringstream ss;
    ss << "{\n";
    ss << "  \"name\": " << jsonEscape(m.name) << ",\n";
    ss << "  \"version\": " << jsonEscape(m.version) << ",\n";
    ss << "  \"description\": " << jsonEscape(m.description) << ",\n";
    ss << "  \"author\": " << jsonEscape(m.author) << ",\n";
    ss << "  \"entry\": " << jsonEscape(m.entry) << ",\n";
    ss << "  \"naag_version\": " << jsonEscape(m.naagVersion) << ",\n";
    appendJsonStringMap(ss, "dependencies", m.dependencies, 2, true);
    appendJsonStringMap(ss, "dev_dependencies", m.devDependencies, 2, true);
    appendJsonStringMap(ss, "metadata", m.metadata, 2, false);
    ss << "}\n";
    writeTextFile(fs::path(projectDir) / "naag.json", ss.str());
}

PackageManifest loadPackageManifest(const std::string& pkgDir) {
    fs::path manifestPath = fs::path(pkgDir) / "naag-package.json";
    if (!fs::exists(manifestPath)) {
        throw std::runtime_error("Package manifest 'naag-package.json' nahi mila: " + pkgDir);
    }
    JsonVal root = StrictJsonParser(readTextFile(manifestPath)).parse();
    if (!std::holds_alternative<JsonObj>(root.data)) {
        throw std::runtime_error("naag-package.json root must be a JSON object.");
    }
    const auto& obj = std::get<JsonObj>(root.data);
    PackageManifest m;
    m.name = requireStringField(obj, "name", "naag-package.json");
    if (!isValidPackageName(m.name)) {
        throw std::runtime_error("naag-package.json: invalid package name '" + m.name + "'.");
    }
    m.version = requireStringField(obj, "version", "naag-package.json");
    if (!isValidSemver(m.version)) {
        throw std::runtime_error("naag-package.json: invalid semver version '" + m.version + "'.");
    }
    m.entry = optionalStringField(obj, "entry", "src/main.ng", "naag-package.json");
    if (!isSafeRelativePath(m.entry)) {
        throw std::runtime_error("naag-package.json: unsafe entry path '" + m.entry + "'.");
    }
    m.description = optionalStringField(obj, "description", "", "naag-package.json");
    m.author = optionalStringField(obj, "author", "", "naag-package.json");
    m.license = optionalStringField(obj, "license", "MIT", "naag-package.json");
    m.minNaagVersion = optionalStringField(obj, "min_naag_version", "1.0.0", "naag-package.json");
    m.dependencies = optionalStringMap(obj, "dependencies", "naag-package.json");
    for (const auto& kv : m.dependencies) {
        if (!isValidPackageName(kv.first)) {
            throw std::runtime_error("naag-package.json: invalid dependency name '" + kv.first + "'.");
        }
    }
    return m;
}

void savePackageManifest(const std::string& pkgDir, const PackageManifest& m) {
    std::ostringstream ss;
    ss << "{\n";
    ss << "  \"name\": " << jsonEscape(m.name) << ",\n";
    ss << "  \"version\": " << jsonEscape(m.version) << ",\n";
    ss << "  \"description\": " << jsonEscape(m.description) << ",\n";
    ss << "  \"author\": " << jsonEscape(m.author) << ",\n";
    ss << "  \"license\": " << jsonEscape(m.license) << ",\n";
    ss << "  \"entry\": " << jsonEscape(m.entry) << ",\n";
    ss << "  \"min_naag_version\": " << jsonEscape(m.minNaagVersion) << ",\n";
    appendJsonStringMap(ss, "dependencies", m.dependencies, 2, false);
    ss << "}\n";
    writeTextFile(fs::path(pkgDir) / "naag-package.json", ss.str());
}

int initProject(const std::string& targetDir, const std::string& name) {
    if (!isValidPackageName(name)) {
        throw std::runtime_error("Invalid project name '" + name + "'. Use letters, digits, '-' or '_' (no spaces or path separators).");
    }
    fs::path root(targetDir);
    if (fs::exists(root / "naag.json")) {
        throw std::runtime_error("Project already initialized: 'naag.json' already exists in " + root.string());
    }
    fs::create_directories(root / "src");
    fs::create_directories(root / "packages");
    fs::create_directories(root / "assets");
    fs::create_directories(root / "build");
    fs::create_directories(root / "tests");

    ProjectManifest m;
    m.name = name;
    m.version = "0.1.0";
    m.description = "A N.A.A.G. project";
    m.author = "Developer";
    m.entry = "src/main.ng";
    m.naagVersion = ">=1.0.0";
    saveProjectManifest(root.string(), m);

    writeTextFile(root / "src" / "main.ng",
                  "shuru {\n    dikha(\"Namaste from " + name + "!\")\n} khatam\n");
    writeTextFile(root / "tests" / "test_main.ng",
                  "shuru {\n    dikha(\"Test passed!\")\n} khatam\n");
    writeTextFile(root / "README.md",
                  "# " + name + "\n\nN.A.A.G. project initialized with `nvm init`.\n\n"
                  "## Commands\n- `nvm run`\n- `nvm build`\n- `nvm check`\n- `nvm clean`\n");
    std::cout << "Initialized N.A.A.G. project '" << name << "' in " << fs::absolute(root).string() << "\n";
    return 0;
}

int cleanProject(const std::string& projectDir) {
    loadProjectManifest(projectDir);
    fs::path buildDir = fs::path(projectDir) / "build";
    int removed = 0;
    if (fs::exists(buildDir) && fs::is_directory(buildDir)) {
        for (const auto& entry : fs::directory_iterator(buildDir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".ngc") {
                fs::remove(entry.path());
                ++removed;
            }
        }
    }
    std::cout << "Cleaned " << removed << " bytecode artifact(s) from build/.\n";
    return 0;
}

// Stubs for Milestone 2 (implemented next in Milestone 2)
int pkgInit(const std::string& targetDir, const std::string& name) {
    if (!isValidPackageName(name)) {
        throw std::runtime_error("Invalid package name '" + name + "'.");
    }
    fs::path root(targetDir);
    if (fs::exists(root / "naag-package.json")) {
        throw std::runtime_error("Package already initialized in " + root.string());
    }
    fs::create_directories(root / "src");
    fs::create_directories(root / "examples");
    fs::create_directories(root / "tests");

    PackageManifest m;
    m.name = name;
    m.version = "1.0.0";
    m.description = "A reusable N.A.A.G. library package";
    m.author = "Developer";
    m.license = "MIT";
    m.entry = "src/main.ng";
    m.minNaagVersion = "1.0.0";
    savePackageManifest(root.string(), m);

    writeTextFile(root / "src" / "main.ng",
                  "// Package: " + name + "\n"
                  "kaam " + name + "_hello() {\n    wapas \"Namaste from " + name + "\"\n}\n");
    writeTextFile(root / "README.md", "# " + name + "\n\nReusable N.A.A.G. package.\n");
    std::cout << "Initialized N.A.A.G. package '" << name << "' in " << fs::absolute(root).string() << "\n";
    return 0;
}

// --- Milestone 2: Local-first Package Manager & Lockfile ---
namespace {

struct ResolvedPkg {
    PackageManifest manifest;
    fs::path sourceDir;
    std::string sourceSpec;
};

fs::path findLocalPackageSource(const fs::path& projectDir, const std::string& nameOrSpec, const std::string& specVal) {
    // Try explicit path spec first (e.g. "../naag-math" or "path:../naag-math")
    std::string candidate = specVal;
    if (candidate.rfind("path:", 0) == 0) {
        candidate = candidate.substr(5);
    }
    fs::path p(candidate);
    if (!candidate.empty() && (p.is_absolute() || candidate.find('/') != std::string::npos ||
        candidate.find('\\') != std::string::npos || candidate[0] == '.')) {
        fs::path resolved = p.is_absolute() ? p : fs::weakly_canonical(projectDir / p);
        if (fs::exists(resolved / "naag-package.json")) {
            return resolved;
        }
        throw std::runtime_error("Local package source not found: " + resolved.string());
    }

    // Search offline local repositories:
    // 1. NAAG_PKG_REPO/<name>
    if (const char* envRepo = std::getenv("NAAG_PKG_REPO")) {
        fs::path r = fs::path(envRepo) / nameOrSpec;
        if (fs::exists(r / "naag-package.json")) return r;
    }
    // 2. <projectDir>/local_packages/<name> or <projectDir>/packages/<name>
    fs::path localRepo = projectDir / "local_packages" / nameOrSpec;
    if (fs::exists(localRepo / "naag-package.json")) return localRepo;
    fs::path pkgRepo = projectDir / "packages" / nameOrSpec;
    if (fs::exists(pkgRepo / "naag-package.json")) return pkgRepo;
    // 3. <HOME>/.naag/packages/<name>
    const char* home = std::getenv("USERPROFILE");
    if (!home) home = std::getenv("HOME");
    if (home) {
        fs::path homeRepo = fs::path(home) / ".naag" / "packages" / nameOrSpec;
        if (fs::exists(homeRepo / "naag-package.json")) return homeRepo;
    }

    throw std::runtime_error("Package '" + nameOrSpec + "' not found in local path or offline repository.");
}

bool isReparseOrSymlink(const fs::path& p, const fs::directory_entry* entry = nullptr) {
    std::error_code ec;
    if (entry ? entry->is_symlink(ec) : fs::is_symlink(p, ec)) return true;
#ifdef _WIN32
    DWORD attrs = GetFileAttributesW(p.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) {
        return true;
    }
#endif
    return false;
}

bool parseSemverTuple(const std::string& ver, int& maj, int& min, int& pat) {
    if (!isValidSemver(ver)) return false;
    size_t d1 = ver.find('.');
    size_t d2 = ver.find('.', d1 + 1);
    maj = std::stoi(ver.substr(0, d1));
    min = std::stoi(ver.substr(d1 + 1, d2 - d1 - 1));
    pat = std::stoi(ver.substr(d2 + 1));
    return true;
}

int compareSemver(const std::string& a, const std::string& b) {
    int a1, a2, a3, b1, b2, b3;
    parseSemverTuple(a, a1, a2, a3);
    parseSemverTuple(b, b1, b2, b3);
    if (a1 != b1) return a1 < b1 ? -1 : 1;
    if (a2 != b2) return a2 < b2 ? -1 : 1;
    if (a3 != b3) return a3 < b3 ? -1 : 1;
    return 0;
}

bool satisfiesVersionSpec(const std::string& actual, const std::string& spec) {
    if (spec.empty() || spec == "*") return true;
    // Path specs are not semver constraints
    if (spec.rfind("path:", 0) == 0 || spec.find('/') != std::string::npos ||
        spec.find('\\') != std::string::npos || spec[0] == '.') {
        return true;
    }
    if (spec.rfind(">=", 0) == 0) {
        std::string req = spec.substr(2);
        if (!isValidSemver(req)) throw std::runtime_error("Invalid version constraint '" + spec + "'.");
        return compareSemver(actual, req) >= 0;
    }
    if (spec[0] == '^') {
        std::string req = spec.substr(1);
        if (!isValidSemver(req)) throw std::runtime_error("Invalid version constraint '" + spec + "'.");
        int a1, a2, a3, r1, r2, r3;
        parseSemverTuple(actual, a1, a2, a3);
        parseSemverTuple(req, r1, r2, r3);
        return a1 == r1 && compareSemver(actual, req) >= 0;
    }
    if (!isValidSemver(spec)) {
        throw std::runtime_error("Invalid version constraint '" + spec + "'.");
    }
    return compareSemver(actual, spec) == 0;
}

void resolveGraphDfs(const fs::path& projectDir,
                     const std::string& pkgName,
                     const std::string& specVal,
                     std::vector<std::string>& visiting,
                     std::map<std::string, ResolvedPkg>& resolved) {
    if (!isValidPackageName(pkgName)) {
        throw std::runtime_error("Invalid package name '" + pkgName + "'.");
    }
    if (std::find(visiting.begin(), visiting.end(), pkgName) != visiting.end()) {
        throw std::runtime_error("Circular dependency detected involving package '" + pkgName + "'.");
    }
    fs::path srcDir = findLocalPackageSource(projectDir, pkgName, specVal);
    if (isReparseOrSymlink(srcDir)) {
        throw std::runtime_error("Security error: symlinks/reparse points are not allowed as package roots: " + srcDir.string());
    }
    PackageManifest pm = loadPackageManifest(srcDir.string());
    if (pm.name != pkgName) {
        throw std::runtime_error("Package name mismatch: expected '" + pkgName + "', got '" + pm.name + "' in " + srcDir.string());
    }
    if (!satisfiesVersionSpec(pm.version, specVal)) {
        throw std::runtime_error("Version constraint not satisfied for '" + pkgName + "': requires '" + specVal + "', found '" + pm.version + "'.");
    }
    auto existing = resolved.find(pkgName);
    if (existing != resolved.end()) {
        if (existing->second.manifest.version != pm.version) {
            throw std::runtime_error("Version conflict for package '" + pkgName + "': " +
                                     existing->second.manifest.version + " vs " + pm.version);
        }
        return;
    }

    visiting.push_back(pkgName);
    for (const auto& dep : pm.dependencies) {
        resolveGraphDfs(srcDir, dep.first, dep.second, visiting, resolved);
    }
    visiting.pop_back();

    resolved[pkgName] = ResolvedPkg{std::move(pm), srcDir, specVal};
}

void safeCopyPackageDir(const fs::path& srcDir, const fs::path& dstDir) {
    fs::path canonSrc = fs::weakly_canonical(srcDir);
    if (isReparseOrSymlink(srcDir) || isReparseOrSymlink(canonSrc)) {
        throw std::runtime_error("Security error: symlinks/reparse points are not allowed in package: " + srcDir.string());
    }
    if (fs::exists(dstDir)) {
        fs::remove_all(dstDir);
    }
    fs::create_directories(dstDir);
    fs::path canonDst = fs::weakly_canonical(dstDir);

    std::error_code ec;
    try {
        for (auto it = fs::recursive_directory_iterator(canonSrc, fs::directory_options::skip_permission_denied, ec);
             it != fs::recursive_directory_iterator(); ++it) {
            if (ec) throw std::runtime_error("Error scanning package directory: " + canonSrc.string());
            if (isReparseOrSymlink(it->path(), &(*it))) {
                throw std::runtime_error("Security error: symlinks/reparse points are not allowed inside packages: " + it->path().string());
            }
            fs::path rel = fs::relative(it->path(), canonSrc, ec);
            if (ec || !isSafeRelativePath(rel.generic_string())) {
                throw std::runtime_error("Security error: unsafe relative path in package: " + rel.string());
            }
            // Skip nested packages/ or build/ directories inside source
            std::string firstComp = rel.begin()->string();
            if (firstComp == ".git" || firstComp == "build" || firstComp == "packages") {
                if (it->is_directory()) it.disable_recursion_pending();
                continue;
            }
            fs::path target = (canonDst / rel).lexically_normal();
            std::string targetStr = target.generic_string();
            std::string dstPrefix = canonDst.generic_string();
            if (targetStr.rfind(dstPrefix, 0) != 0) {
                throw std::runtime_error("Security error: path traversal outside package directory.");
            }
            if (it->is_directory()) {
                fs::create_directories(target);
            } else if (it->is_regular_file()) {
                fs::create_directories(target.parent_path());
                fs::copy_file(it->path(), target, fs::copy_options::overwrite_existing);
            }
        }
    } catch (...) {
        std::error_code rmEc;
        fs::remove_all(dstDir, rmEc);
        throw;
    }
}

void saveLockfile(const fs::path& projectDir, const std::vector<LockEntry>& entries) {
    std::ostringstream ss;
    ss << "{\n";
    ss << "  \"lockfile_version\": 1,\n";
    ss << "  \"packages\": {\n";
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        ss << "    " << jsonEscape(e.name) << ": {\n";
        ss << "      \"version\": " << jsonEscape(e.version) << ",\n";
        ss << "      \"source\": " << jsonEscape(e.source) << ",\n";
        ss << "      \"entry\": " << jsonEscape(e.entry) << ",\n";
        ss << "      \"integrity\": " << jsonEscape(e.integrity) << "\n";
        ss << "    }" << (i + 1 < entries.size() ? "," : "") << "\n";
    }
    ss << "  }\n";
    ss << "}\n";
    writeTextFile(projectDir / "naag-lock.json", ss.str());
}

std::map<std::string, LockEntry> loadLockfile(const fs::path& projectDir) {
    fs::path lockPath = projectDir / "naag-lock.json";
    if (!fs::exists(lockPath)) {
        throw std::runtime_error("Lockfile 'naag-lock.json' nahi mila. Pehle 'nvm pkg install' chalayein.");
    }
    JsonVal root = StrictJsonParser(readTextFile(lockPath)).parse();
    if (!std::holds_alternative<JsonObj>(root.data)) {
        throw std::runtime_error("naag-lock.json must be a JSON object.");
    }
    const auto& obj = std::get<JsonObj>(root.data);
    auto pkgsIt = obj.find("packages");
    if (pkgsIt == obj.end() || !std::holds_alternative<JsonObj>(pkgsIt->second.data)) {
        throw std::runtime_error("naag-lock.json: missing 'packages' object.");
    }
    std::map<std::string, LockEntry> res;
    for (const auto& kv : std::get<JsonObj>(pkgsIt->second.data)) {
        if (!std::holds_alternative<JsonObj>(kv.second.data)) {
            throw std::runtime_error("naag-lock.json: invalid entry for '" + kv.first + "'.");
        }
        const auto& po = std::get<JsonObj>(kv.second.data);
        LockEntry le;
        le.name = kv.first;
        le.version = requireStringField(po, "version", "naag-lock.json");
        le.source = requireStringField(po, "source", "naag-lock.json");
        le.entry = requireStringField(po, "entry", "naag-lock.json");
        le.integrity = requireStringField(po, "integrity", "naag-lock.json");
        res[kv.first] = std::move(le);
    }
    return res;
}

} // namespace

int pkgAdd(const std::string& projectDir, const std::string& spec, bool dev) {
    ProjectManifest m = loadProjectManifest(projectDir);
    fs::path srcDir = findLocalPackageSource(fs::path(projectDir), spec, spec);
    PackageManifest pm = loadPackageManifest(srcDir.string());

    if (m.dependencies.find(pm.name) != m.dependencies.end() ||
        m.devDependencies.find(pm.name) != m.devDependencies.end()) {
        throw std::runtime_error("Duplicate dependency: '" + pm.name + "' is already listed in naag.json.");
    }
    if (dev) {
        m.devDependencies[pm.name] = spec;
    } else {
        m.dependencies[pm.name] = spec;
    }
    // Validate full dependency graph & install before committing naag.json
    ProjectManifest prevManifest = loadProjectManifest(projectDir);
    saveProjectManifest(projectDir, m);
    try {
        int rc = pkgInstall(projectDir);
        std::cout << "Added " << (dev ? "dev " : "") << "dependency '" << pm.name << "' (" << pm.version << ").\n";
        return rc;
    } catch (...) {
        saveProjectManifest(projectDir, prevManifest);
        throw;
    }
}

int pkgRemove(const std::string& projectDir, const std::string& name) {
    if (!isValidPackageName(name)) {
        throw std::runtime_error("Invalid package name '" + name + "'.");
    }
    ProjectManifest m = loadProjectManifest(projectDir);
    size_t erased = m.dependencies.erase(name) + m.devDependencies.erase(name);
    if (erased == 0) {
        throw std::runtime_error("Dependency '" + name + "' is not in naag.json.");
    }
    saveProjectManifest(projectDir, m);
    fs::path installedDir = fs::path(projectDir) / "packages" / name;
    if (fs::exists(installedDir)) {
        fs::remove_all(installedDir);
    }
    std::cout << "Removed dependency '" << name << "'.\n";
    return pkgInstall(projectDir);
}

int pkgInstall(const std::string& projectDir) {
    ProjectManifest m = loadProjectManifest(projectDir);
    fs::path root(projectDir);
    fs::create_directories(root / "packages");

    std::vector<std::string> visiting;
    std::map<std::string, ResolvedPkg> resolved;
    for (const auto& kv : m.dependencies) {
        resolveGraphDfs(root, kv.first, kv.second, visiting, resolved);
    }
    for (const auto& kv : m.devDependencies) {
        resolveGraphDfs(root, kv.first, kv.second, visiting, resolved);
    }

    std::vector<LockEntry> lockEntries;
    for (const auto& kv : resolved) {
        const auto& rp = kv.second;
        fs::path dstDir = root / "packages" / rp.manifest.name;
        if (fs::weakly_canonical(rp.sourceDir) != fs::weakly_canonical(dstDir)) {
            safeCopyPackageDir(rp.sourceDir, dstDir);
        }
        fs::path entryFile = dstDir / rp.manifest.entry;
        if (!fs::exists(entryFile)) {
            throw std::runtime_error("Package '" + rp.manifest.name + "' missing entry file: " + rp.manifest.entry);
        }
        LockEntry le;
        le.name = rp.manifest.name;
        le.version = rp.manifest.version;
        le.source = rp.sourceSpec;
        le.entry = rp.manifest.entry;
        le.integrity = computeDirectoryFingerprint(dstDir);
        lockEntries.push_back(std::move(le));
    }

    saveLockfile(root, lockEntries);
    std::cout << "Installed " << lockEntries.size() << " package(s) and updated naag-lock.json.\n";
    return 0;
}

int pkgList(const std::string& projectDir) {
    ProjectManifest m = loadProjectManifest(projectDir);
    std::cout << "Project: " << m.name << " (" << m.version << ")\n";
    if (m.dependencies.empty() && m.devDependencies.empty()) {
        std::cout << "  (no dependencies)\n";
        return 0;
    }
    for (const auto& kv : m.dependencies) {
        fs::path p = fs::path(projectDir) / "packages" / kv.first / "naag-package.json";
        std::string status = fs::exists(p) ? "installed" : "missing";
        std::cout << "  - " << kv.first << " [" << kv.second << "] (" << status << ")\n";
    }
    for (const auto& kv : m.devDependencies) {
        fs::path p = fs::path(projectDir) / "packages" / kv.first / "naag-package.json";
        std::string status = fs::exists(p) ? "installed" : "missing";
        std::cout << "  - " << kv.first << " [" << kv.second << "] (dev, " << status << ")\n";
    }
    return 0;
}

int pkgVerify(const std::string& projectDir) {
    ProjectManifest m = loadProjectManifest(projectDir);
    fs::path root(projectDir);
    auto locks = loadLockfile(root);

    auto checkDep = [&](const std::string& name) {
        if (locks.find(name) == locks.end()) {
            throw std::runtime_error("Verification failed: '" + name + "' missing from naag-lock.json.");
        }
    };
    for (const auto& kv : m.dependencies) checkDep(kv.first);
    for (const auto& kv : m.devDependencies) checkDep(kv.first);

    for (const auto& kv : locks) {
        const LockEntry& le = kv.second;
        fs::path pkgDir = root / "packages" / le.name;
        if (!fs::exists(pkgDir)) {
            throw std::runtime_error("Verification failed: package directory missing: " + pkgDir.string());
        }
        PackageManifest pm = loadPackageManifest(pkgDir.string());
        if (pm.version != le.version) {
            throw std::runtime_error("Verification failed: version mismatch for '" + le.name + "' (" + pm.version + " vs " + le.version + ").");
        }
        if (!fs::exists(pkgDir / pm.entry)) {
            throw std::runtime_error("Verification failed: missing entry file for '" + le.name + "'.");
        }
        std::string actual;
        if (le.integrity.rfind("sha256:", 0) == 0) {
            // Verify using maintained SHA-256 helper
            actual = "";
            fs::path exeDir;
#ifdef _WIN32
            char buf[4096];
            DWORD n = GetModuleFileNameA(nullptr, buf, sizeof(buf));
            if (n > 0) exeDir = fs::path(std::string(buf, n)).parent_path();
#else
            char buf[4096];
            ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
            if (n > 0) exeDir = fs::path(std::string(buf, n)).parent_path();
#endif
            fs::path helper;
            std::vector<fs::path> candidates;
            if (const char* nh = std::getenv("NAAG_HOME")) candidates.push_back(fs::path(nh) / "registry" / "crypto_helper.py");
            if (!exeDir.empty()) {
                candidates.push_back(exeDir / "registry" / "crypto_helper.py");
                candidates.push_back(exeDir.parent_path() / "registry" / "crypto_helper.py");
            }
            candidates.push_back(fs::current_path() / "registry" / "crypto_helper.py");
            for (const auto& c : candidates) {
                if (fs::exists(c)) { helper = c; break; }
            }
            if (helper.empty()) {
                throw std::runtime_error("Cannot verify sha256 integrity: registry/crypto_helper.py not found.");
            }
            fs::path tmpOut = fs::temp_directory_path() / ("naag_sha_" + std::to_string(std::hash<std::string>{}(pkgDir.string())) + ".txt");
            std::string cmd = "python \"" + helper.string() + "\" sha256-dir \"" + pkgDir.string() + "\" > \"" + tmpOut.string() + "\"";
#ifndef _WIN32
            cmd = "python3 \"" + helper.string() + "\" sha256-dir \"" + pkgDir.string() + "\" > \"" + tmpOut.string() + "\"";
#endif
            int rc = std::system(cmd.c_str());
            if (rc == 0 && fs::exists(tmpOut)) {
                actual = readTextFile(tmpOut);
                while (!actual.empty() && (actual.back() == '\n' || actual.back() == '\r' || actual.back() == ' ')) actual.pop_back();
            }
            std::error_code rmEc;
            fs::remove(tmpOut, rmEc);
        } else {
            actual = computeDirectoryFingerprint(pkgDir);
        }
        if (actual != le.integrity) {
            throw std::runtime_error("Verification failed: integrity checksum mismatch for '" + le.name + "' (expected " + le.integrity + ", got " + actual + ").");
        }
    }
    std::cout << "Verified " << locks.size() << " installed package(s) against naag-lock.json.\n";
    return 0;
}

std::string resolveInstalledPackageEntry(const std::string& startDir, const std::string& pkgName) {
    if (!isValidPackageName(pkgName) || startDir.empty()) return "";
    std::error_code ec;
    fs::path cur = fs::weakly_canonical(fs::path(startDir), ec);
    if (ec) cur = fs::path(startDir);
    for (int depth = 0; depth < 8; ++depth) {
        fs::path pkgDir = cur / "packages" / pkgName;
        if (fs::exists(pkgDir / "naag-package.json")) {
            PackageManifest pm = loadPackageManifest(pkgDir.string());
            fs::path entry = pkgDir / pm.entry;
            if (fs::exists(entry)) {
                return entry.lexically_normal().string();
            }
        }
        if (!cur.has_parent_path() || cur == cur.parent_path()) break;
        cur = cur.parent_path();
    }
    return "";
}

namespace {
fs::path findRegistryClientScript() {
    fs::path exeDir;
#ifdef _WIN32
    char buf[4096];
    DWORD n = GetModuleFileNameA(nullptr, buf, sizeof(buf));
    if (n > 0) exeDir = fs::path(std::string(buf, n)).parent_path();
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t sz = sizeof(buf);
    if (_NSGetExecutablePath(buf, &sz) == 0) exeDir = fs::path(buf).parent_path();
#else
    char buf[4096];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) exeDir = fs::path(std::string(buf, n)).parent_path();
#endif
    std::vector<fs::path> candidates;
    if (const char* nh = std::getenv("NAAG_HOME")) candidates.push_back(fs::path(nh) / "registry" / "registry_client.py");
    if (!exeDir.empty()) {
        candidates.push_back(exeDir / "registry" / "registry_client.py");
        candidates.push_back(exeDir.parent_path() / "registry" / "registry_client.py");
    }
    candidates.push_back(fs::current_path() / "registry" / "registry_client.py");
    for (const auto& c : candidates) {
        if (fs::exists(c)) return c;
    }
    throw std::runtime_error("Registry client not found (expected registry/registry_client.py).");
}

int runRegistryCli(const std::vector<std::string>& args) {
    fs::path script = findRegistryClientScript();
#ifdef _WIN32
    auto quoteWin = [](const std::string& s) {
        std::string out = "\"";
        for (char c : s) {
            if (c == '"') out += "\\\"";
            else out += c;
        }
        out += "\"";
        return out;
    };
    std::string cmdline = "python " + quoteWin(script.string());
    for (const auto& a : args) cmdline += " " + quoteWin(a);
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<char> mut(cmdline.begin(), cmdline.end());
    mut.push_back('\0');
    if (!CreateProcessA(nullptr, mut.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) {
        throw std::runtime_error("Failed to launch python registry client.");
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return static_cast<int>(exitCode);
#else
    pid_t pid = fork();
    if (pid < 0) throw std::runtime_error("Failed to fork for registry client.");
    if (pid == 0) {
        std::vector<char*> argv;
        std::string py = "python3";
        std::string sc = script.string();
        argv.push_back(const_cast<char*>(py.c_str()));
        argv.push_back(const_cast<char*>(sc.c_str()));
        std::vector<std::string> copyArgs = args;
        for (auto& a : copyArgs) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execvp("python3", argv.data());
        _exit(127);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return 1;
#endif
}
} // namespace

int pkgSearch(const std::string& query) {
    return runRegistryCli({"search", query});
}

int pkgInfo(const std::string& name) {
    return runRegistryCli({"info", name});
}

int pkgInstallRemote(const std::string& projectDir, const std::string& spec) {
    return runRegistryCli({"install", projectDir, spec});
}

int pkgPublish(const std::string& projectDir, const std::vector<std::string>& extraArgs) {
    std::vector<std::string> args = {"publish", projectDir};
    args.insert(args.end(), extraArgs.begin(), extraArgs.end());
    return runRegistryCli(args);
}

int pkgOwner(const std::vector<std::string>& args) {
    std::vector<std::string> full = {"owner"};
    full.insert(full.end(), args.begin(), args.end());
    return runRegistryCli(full);
}

int pkgLogin(const std::vector<std::string>& args) {
    std::vector<std::string> full = {"login"};
    full.insert(full.end(), args.begin(), args.end());
    return runRegistryCli(full);
}

int pkgLogout() {
    return runRegistryCli({"logout"});
}

} // namespace naag
