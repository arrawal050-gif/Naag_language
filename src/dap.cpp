#include "dap.hpp"
#include "compiler.hpp"
#include "serializer.hpp"
#include "token.hpp"
#include "vm.hpp"

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_set>
#include <vector>

namespace naag {

namespace {

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(std::move(line));
    }
    return lines;
}

void printCliHelp() {
    std::cout << "Naag Debugger Commands:\n"
              << "  n / next / s / step  - Agli line par jao\n"
              << "  c / continue         - Agle breakpoint tak chalao\n"
              << "  b <line>             - Breakpoint lagao\n"
              << "  d <line>             - Breakpoint hatao\n"
              << "  p <var>              - Variable ki value dekho\n"
              << "  vars                 - Sabhi variables dekho\n"
              << "  stack                - Call stack dekho\n"
              << "  q / quit             - Debugger band karo\n";
}

} // namespace

void runCliDebugger(const std::string& sourcePath,
                    const std::string& sourceText,
                    const BytecodeChunk& chunk) {
    auto lines = splitLines(sourceText);
    NVM vm;
    vm.setStopOnEntry(true);

    std::cout << "Naag Debugger shuru hua: " << sourcePath << "\n";
    printCliHelp();

    vm.setDebugHook([&](const DebugSnapshot& snap,
                        const std::vector<CallFrame>& frames) -> DebugAction {
        std::string srcLine = (snap.line >= 1 && static_cast<size_t>(snap.line) <= lines.size())
                                  ? lines[static_cast<size_t>(snap.line - 1)]
                                  : "";
        std::cout << "\n[Line " << snap.line << " | " << snap.functionName << "] " << srcLine << "\n";

        while (true) {
            std::cout << "(naag-dbg) " << std::flush;
            std::string cmdLine;
            if (!std::getline(std::cin, cmdLine)) {
                return DebugAction::QUIT;
            }
            std::istringstream iss(cmdLine);
            std::string cmd;
            iss >> cmd;
            if (cmd.empty() || cmd == "n" || cmd == "next") {
                return DebugAction::STEP_OVER;
            }
            if (cmd == "s" || cmd == "step") {
                return DebugAction::STEP_IN;
            }
            if (cmd == "c" || cmd == "continue") {
                return DebugAction::CONTINUE;
            }
            if (cmd == "q" || cmd == "quit" || cmd == "exit") {
                return DebugAction::QUIT;
            }
            if (cmd == "h" || cmd == "help") {
                printCliHelp();
                continue;
            }
            if (cmd == "b" || cmd == "break") {
                int bpLine = 0;
                if (iss >> bpLine && bpLine > 0) {
                    vm.addBreakpoint(bpLine);
                    std::cout << "Breakpoint lagaya gaya: Line " << bpLine << "\n";
                } else {
                    std::cout << "Usage: b <line_number>\n";
                }
                continue;
            }
            if (cmd == "d" || cmd == "del") {
                int bpLine = 0;
                if (iss >> bpLine && bpLine > 0) {
                    vm.removeBreakpoint(bpLine);
                    std::cout << "Breakpoint hataya gaya: Line " << bpLine << "\n";
                } else {
                    std::cout << "Usage: d <line_number>\n";
                }
                continue;
            }
            if (cmd == "p" || cmd == "print") {
                std::string varName;
                if (!(iss >> varName)) {
                    std::cout << "Usage: p <variable_name>\n";
                    continue;
                }
                auto it = frames.back().locals.find(varName);
                if (it != frames.back().locals.end()) {
                    std::cout << varName << " = " << valueToString(it->second) << "\n";
                } else {
                    auto git = frames.front().locals.find(varName);
                    if (git != frames.front().locals.end()) {
                        std::cout << varName << " = " << valueToString(git->second) << "\n";
                    } else {
                        std::cout << "Variable '" << varName << "' abhi define nahi hai.\n";
                    }
                }
                continue;
            }
            if (cmd == "vars") {
                std::cout << "--- Current Scope (" << snap.functionName << ") ---\n";
                for (const auto& kv : frames.back().locals) {
                    if (kv.first.rfind("__iter_", 0) == 0 || kv.first.rfind("__rep_", 0) == 0) continue;
                    std::cout << "  " << kv.first << " = " << valueToString(kv.second) << "\n";
                }
                if (frames.size() > 1) {
                    std::cout << "--- Globals (<shuru>) ---\n";
                    for (const auto& kv : frames.front().locals) {
                        if (kv.first.rfind("__iter_", 0) == 0 || kv.first.rfind("__rep_", 0) == 0) continue;
                        std::cout << "  " << kv.first << " = " << valueToString(kv.second) << "\n";
                    }
                }
                continue;
            }
            if (cmd == "stack") {
                for (size_t i = frames.size(); i > 0; --i) {
                    std::cout << "  #" << (frames.size() - i) << " "
                              << frames[i - 1].functionName << "\n";
                }
                continue;
            }
            std::cout << "Anjaan command '" << cmd << "'. 'help' likho commands dekhne ke liye.\n";
        }
    });

    vm.execute(chunk);
    std::cout << "\nProgram khatam ho gaya.\n";
}

// --- Debug Adapter Protocol (DAP) Implementation ---
namespace {

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

std::string jsonGetString(const std::string& json, const std::string& key) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return "";
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return "";
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return "";
    ++pos;
    std::string out;
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '\\' && pos < json.size()) {
            char esc = json[pos++];
            switch (esc) {
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                default: out.push_back(esc); break;
            }
        } else if (c == '"') {
            break;
        } else {
            out.push_back(c);
        }
    }
    return out;
}

int jsonGetInt(const std::string& json, const std::string& key, int fallback = 0) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return fallback;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return fallback;
    ++pos;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t')) ++pos;
    try {
        size_t idx = 0;
        int val = std::stoi(json.substr(pos), &idx);
        if (idx > 0) return val;
    } catch (...) {}
    return fallback;
}

bool jsonGetBool(const std::string& json, const std::string& key, bool fallback = false) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return fallback;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return fallback;
    ++pos;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t')) ++pos;
    if (json.compare(pos, 4, "true") == 0) return true;
    if (json.compare(pos, 5, "false") == 0) return false;
    return fallback;
}

std::vector<int> jsonGetBreakpointLines(const std::string& json) {
    std::vector<int> lines;
    size_t pos = json.find("\"breakpoints\"");
    if (pos == std::string::npos) return lines;
    pos = json.find('[', pos);
    if (pos == std::string::npos) return lines;
    size_t endPos = json.find(']', pos);
    if (endPos == std::string::npos) return lines;

    std::string arr = json.substr(pos, endPos - pos + 1);
    size_t cur = 0;
    while ((cur = arr.find("\"line\"", cur)) != std::string::npos) {
        int ln = jsonGetInt(arr.substr(cur), "line", -1);
        if (ln > 0) lines.push_back(ln);
        cur += 6;
    }
    return lines;
}

class DapStreamBuf : public std::streambuf {
public:
    using EmitFn = std::function<void(const std::string&)>;
    DapStreamBuf(EmitFn emit, std::string category)
        : emit_(std::move(emit)), category_(std::move(category)) {}

protected:
    int overflow(int c) override {
        if (c != EOF) {
            buf_.push_back(static_cast<char>(c));
            if (c == '\n') flushBuf();
        }
        return c;
    }

    int sync() override {
        flushBuf();
        return 0;
    }

private:
    EmitFn emit_;
    std::string category_;
    std::string buf_;

    void flushBuf() {
        if (!buf_.empty()) {
            emit_(buf_);
            buf_.clear();
        }
    }
};

} // namespace

int runDapServer() {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif

    std::mutex ioMutex;
    int nextSeq = 1;

    auto sendRawDap = [&](const std::string& body) {
        std::lock_guard<std::mutex> lk(ioMutex);
        std::string header = "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n";
        std::fwrite(header.data(), 1, header.size(), stdout);
        std::fwrite(body.data(), 1, body.size(), stdout);
        std::fflush(stdout);
    };

    auto sendResponse = [&](int reqSeq, const std::string& cmd, bool ok,
                            const std::string& bodyJson = "{}",
                            const std::string& msg = "") {
        std::ostringstream oss;
        oss << "{\"seq\":" << nextSeq++ << ",\"type\":\"response\""
            << ",\"request_seq\":" << reqSeq
            << ",\"command\":\"" << jsonEscape(cmd) << "\""
            << ",\"success\":" << (ok ? "true" : "false");
        if (!ok && !msg.empty()) {
            oss << ",\"message\":\"" << jsonEscape(msg) << "\"";
        }
        if (!bodyJson.empty() && bodyJson != "{}") {
            oss << ",\"body\":" << bodyJson;
        }
        oss << "}";
        sendRawDap(oss.str());
    };

    auto sendEvent = [&](const std::string& eventName, const std::string& bodyJson = "{}") {
        std::ostringstream oss;
        oss << "{\"seq\":" << nextSeq++ << ",\"type\":\"event\""
            << ",\"event\":\"" << jsonEscape(eventName) << "\"";
        if (!bodyJson.empty() && bodyJson != "{}") {
            oss << ",\"body\":" << bodyJson;
        }
        oss << "}";
        sendRawDap(oss.str());
    };

    DapStreamBuf outBuf([&](const std::string& txt) {
        sendEvent("output", "{\"category\":\"stdout\",\"output\":\"" + jsonEscape(txt) + "\"}");
    }, "stdout");
    DapStreamBuf errBuf([&](const std::string& txt) {
        sendEvent("output", "{\"category\":\"stderr\",\"output\":\"" + jsonEscape(txt) + "\"}");
    }, "stderr");

    auto* oldCout = std::cout.rdbuf(&outBuf);
    auto* oldCerr = std::cerr.rdbuf(&errBuf);

    std::string programPath;
    bool stopOnEntry = false;
    BytecodeChunk chunk;
    bool hasChunk = false;
    NVM vm;

    std::mutex dbgMutex;
    std::condition_variable dbgCv;
    bool isPaused = false;
    bool hasPendingAction = false;
    bool disconnectRequested = false;
    DebugAction pendingAction = DebugAction::CONTINUE;
    DebugSnapshot currentSnap;
    std::vector<CallFrame> currentFrames;
    std::thread vmThread;
    bool vmStarted = false;

    auto readDapMessage = [&]() -> std::string {
        constexpr int kMaxDapContentLength = 4 * 1024 * 1024;
        std::string headerLine;
        int contentLength = -1;
        while (true) {
            headerLine.clear();
            int ch = 0;
            while ((ch = std::fgetc(stdin)) != EOF) {
                if (ch == '\n') break;
                if (ch != '\r') headerLine.push_back(static_cast<char>(ch));
                if (headerLine.size() > 8192) return "";
            }
            if (ch == EOF && headerLine.empty()) return "";
            if (headerLine.empty()) break;
            std::string low = headerLine;
            for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (low.rfind("content-length:", 0) == 0) {
                try {
                    contentLength = std::stoi(headerLine.substr(15));
                } catch (...) {
                    return "";
                }
            }
        }
        if (contentLength <= 0 || contentLength > kMaxDapContentLength) return "";
        std::string body(static_cast<size_t>(contentLength), '\0');
        size_t totalRead = 0;
        while (totalRead < static_cast<size_t>(contentLength)) {
            size_t r = std::fread(&body[totalRead], 1,
                                  static_cast<size_t>(contentLength) - totalRead, stdin);
            if (r == 0) return "";
            totalRead += r;
        }
        return body;
    };

    while (true) {
        std::string msg = readDapMessage();
        if (msg.empty()) break;

        size_t firstNonWs = msg.find_first_not_of(" \t\r\n");
        if (firstNonWs == std::string::npos || msg[firstNonWs] != '{') {
            sendResponse(0, "", false, "{}", "Malformed DAP JSON payload.");
            continue;
        }

        int reqSeq = jsonGetInt(msg, "seq", 0);
        std::string cmd = jsonGetString(msg, "command");
        if (cmd.empty()) {
            sendResponse(reqSeq, "", false, "{}", "Missing DAP command.");
            continue;
        }

        if (cmd == "initialize") {
            sendResponse(reqSeq, cmd, true,
                         "{\"supportsConfigurationDoneRequest\":true,\"supportsTerminateRequest\":true}");
            sendEvent("initialized");
        } else if (cmd == "launch") {
            programPath = jsonGetString(msg, "program");
            stopOnEntry = jsonGetBool(msg, "stopOnEntry", false);
            try {
                if (programPath.size() >= 4 &&
                    programPath.substr(programPath.size() - 4) == ".ngc") {
                    chunk = Serializer::readFromFile(programPath);
                } else {
                    std::ifstream in(programPath);
                    if (!in) {
                        throw std::runtime_error("File khul nahi paayi: " + programPath);
                    }
                    std::ostringstream ss;
                    ss << in.rdbuf();
                    Lexer lexer(ss.str());
                    Compiler compiler(lexer.tokenize());
                    chunk = compiler.compile();
                }
                hasChunk = true;
                sendResponse(reqSeq, cmd, true);
            } catch (const std::exception& ex) {
                sendResponse(reqSeq, cmd, false, "{}", ex.what());
            }
        } else if (cmd == "setBreakpoints") {
            auto bpLines = jsonGetBreakpointLines(msg);
            std::unordered_set<int> bpSet(bpLines.begin(), bpLines.end());
            vm.setBreakpoints(bpSet);
            std::ostringstream b;
            b << "{\"breakpoints\":[";
            for (size_t i = 0; i < bpLines.size(); ++i) {
                if (i > 0) b << ",";
                b << "{\"verified\":true,\"line\":" << bpLines[i] << "}";
            }
            b << "]}";
            sendResponse(reqSeq, cmd, true, b.str());
        } else if (cmd == "configurationDone") {
            sendResponse(reqSeq, cmd, true);
            if (hasChunk && !vmStarted) {
                vmStarted = true;
                vm.setStopOnEntry(stopOnEntry);
                vm.setDebugHook([&](const DebugSnapshot& snap,
                                    const std::vector<CallFrame>& frames) -> DebugAction {
                    {
                        std::lock_guard<std::mutex> lk(dbgMutex);
                        if (disconnectRequested) {
                            return DebugAction::QUIT;
                        }
                        currentSnap = snap;
                        currentFrames = frames;
                        isPaused = true;
                        hasPendingAction = false;
                    }
                    std::string reason = (vm.getBreakpoints().count(snap.line) > 0)
                                             ? "breakpoint"
                                             : "step";
                    sendEvent("stopped",
                              "{\"reason\":\"" + reason + "\",\"threadId\":1,\"allThreadsStopped\":true}");

                    std::unique_lock<std::mutex> lk(dbgMutex);
                    dbgCv.wait(lk, [&]() { return hasPendingAction || disconnectRequested; });
                    isPaused = false;
                    return disconnectRequested ? DebugAction::QUIT : pendingAction;
                });

                vmThread = std::thread([&]() {
                    try {
                        vm.execute(chunk);
                    } catch (const std::exception& ex) {
                        sendEvent("output",
                                  "{\"category\":\"stderr\",\"output\":\"" +
                                      jsonEscape(std::string(ex.what()) + "\n") + "\"}");
                    }
                    std::cout.flush();
                    std::cerr.flush();
                    sendEvent("terminated");
                    sendEvent("exited", "{\"exitCode\":0}");
                });
            }
        } else if (cmd == "threads") {
            sendResponse(reqSeq, cmd, true,
                         "{\"threads\":[{\"id\":1,\"name\":\"Naag Main Thread\"}]}");
        } else if (cmd == "stackTrace") {
            std::lock_guard<std::mutex> lk(dbgMutex);
            std::ostringstream b;
            b << "{\"stackFrames\":[";
            for (size_t idx = 0; idx < currentFrames.size(); ++idx) {
                size_t fIdx = currentFrames.size() - 1 - idx;
                if (idx > 0) b << ",";
                int ln = (idx == 0) ? currentSnap.line : 1;
                b << "{\"id\":" << (fIdx + 1)
                  << ",\"name\":\"" << jsonEscape(currentFrames[fIdx].functionName) << "\""
                  << ",\"source\":{\"path\":\"" << jsonEscape(programPath) << "\"}"
                  << ",\"line\":" << ln << ",\"column\":1}";
            }
            b << "],\"totalFrames\":" << currentFrames.size() << "}";
            sendResponse(reqSeq, cmd, true, b.str());
        } else if (cmd == "scopes") {
            int frameId = jsonGetInt(msg, "frameId", 1);
            int localsRef = frameId * 10 + 1;
            std::ostringstream b;
            b << "{\"scopes\":[{\"name\":\"Locals\",\"variablesReference\":" << localsRef
              << ",\"expensive\":false},{\"name\":\"Globals\",\"variablesReference\":2,\"expensive\":false}]}";
            sendResponse(reqSeq, cmd, true, b.str());
        } else if (cmd == "variables") {
            int varRef = jsonGetInt(msg, "variablesReference", 0);
            std::lock_guard<std::mutex> lk(dbgMutex);
            std::ostringstream b;
            b << "{\"variables\":[";
            bool first = true;
            const std::unordered_map<std::string, Value>* mapPtr = nullptr;
            if (varRef == 2 && !currentFrames.empty()) {
                mapPtr = &currentFrames.front().locals;
            } else if (varRef >= 11) {
                size_t fIdx = static_cast<size_t>((varRef - 1) / 10 - 1);
                if (fIdx < currentFrames.size()) {
                    mapPtr = &currentFrames[fIdx].locals;
                }
            }
            if (mapPtr) {
                for (const auto& kv : *mapPtr) {
                    if (kv.first.rfind("__iter_", 0) == 0 || kv.first.rfind("__rep_", 0) == 0) continue;
                    if (!first) b << ",";
                    first = false;
                    b << "{\"name\":\"" << jsonEscape(kv.first) << "\""
                      << ",\"value\":\"" << jsonEscape(valueToString(kv.second)) << "\""
                      << ",\"variablesReference\":0}";
                }
            }
            b << "]}";
            sendResponse(reqSeq, cmd, true, b.str());
        } else if (cmd == "continue") {
            sendResponse(reqSeq, cmd, true, "{\"allThreadsContinued\":true}");
            std::lock_guard<std::mutex> lk(dbgMutex);
            if (isPaused) {
                pendingAction = DebugAction::CONTINUE;
                hasPendingAction = true;
                dbgCv.notify_all();
            }
        } else if (cmd == "next") {
            sendResponse(reqSeq, cmd, true);
            std::lock_guard<std::mutex> lk(dbgMutex);
            if (isPaused) {
                pendingAction = DebugAction::STEP_OVER;
                hasPendingAction = true;
                dbgCv.notify_all();
            }
        } else if (cmd == "stepIn") {
            sendResponse(reqSeq, cmd, true);
            std::lock_guard<std::mutex> lk(dbgMutex);
            if (isPaused) {
                pendingAction = DebugAction::STEP_IN;
                hasPendingAction = true;
                dbgCv.notify_all();
            }
        } else if (cmd == "pause") {
            sendResponse(reqSeq, cmd, true);
            vm.setStopOnEntry(true);
        } else if (cmd == "disconnect" || cmd == "terminate") {
            {
                std::lock_guard<std::mutex> lk(dbgMutex);
                disconnectRequested = true;
                pendingAction = DebugAction::QUIT;
                hasPendingAction = true;
                dbgCv.notify_all();
            }
            sendResponse(reqSeq, cmd, true);
            break;
        } else {
            sendResponse(reqSeq, cmd, true);
        }
    }

    if (vmThread.joinable()) {
        {
            std::lock_guard<std::mutex> lk(dbgMutex);
            disconnectRequested = true;
            pendingAction = DebugAction::QUIT;
            hasPendingAction = true;
            dbgCv.notify_all();
        }
        vmThread.join();
    }

    std::cout.rdbuf(oldCout);
    std::cerr.rdbuf(oldCerr);
    return 0;
}

} // namespace naag
