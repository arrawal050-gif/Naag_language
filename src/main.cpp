#include "autofix.hpp"
#include "bytecode.hpp"
#include "compiler.hpp"
#include "dap.hpp"
#include "pkg.hpp"
#include "serializer.hpp"
#include "stdlib.hpp"
#include "token.hpp"
#include "vm.hpp"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

std::string readFileText(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("Source file khul nahi paayi: " + path);
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string makeNgcPath(const std::string& ngPath) {
    if (ngPath.size() >= 3 && ngPath.substr(ngPath.size() - 3) == ".ng") {
        return ngPath.substr(0, ngPath.size() - 3) + ".ngc";
    }
    return ngPath + ".ngc";
}

void writeFileText(const std::string& path, const std::string& content) {
    std::ofstream out(path, std::ios::trunc);
    if (!out) {
        throw std::runtime_error("File save karne mein dikkat aayi: " + path);
    }
    out << content;
}

void setScriptDirFromPath(const std::string& filePath) {
    std::error_code ec;
    std::filesystem::path absPath = std::filesystem::absolute(std::filesystem::path(filePath), ec);
    if (!ec && absPath.has_parent_path()) {
        naag::StdLib::setScriptDir(absPath.parent_path().lexically_normal().string());
    } else {
        naag::StdLib::setScriptDir("");
    }
}

void printErrorWithSourcePointer(const std::string& errMsg,
                                 const std::string& sourceText,
                                 const std::string& srcPath) {
    std::cerr << errMsg << "\n";
    int errLine = 0;
    if (errMsg.rfind("Line ", 0) == 0) {
        try {
            errLine = std::stoi(errMsg.substr(5));
        } catch (...) {
            errLine = 0;
        }
    }
    if (errLine > 0 && !sourceText.empty()) {
        std::istringstream iss(sourceText);
        std::string lineStr;
        int cur = 0;
        while (std::getline(iss, lineStr)) {
            ++cur;
            if (!lineStr.empty() && lineStr.back() == '\r') {
                lineStr.pop_back();
            }
            if (cur == errLine) {
                std::string numStr = std::to_string(errLine);
                std::string pad(numStr.size(), ' ');
                std::cerr << "  " << numStr << " | " << lineStr << "\n";
                std::cerr << "  " << pad << " | " << std::string(lineStr.size(), ' ') << "^\n";
                break;
            }
        }
    }
    if (!srcPath.empty()) {
        std::cerr << "Tip: Is error ko automatically theek karne ke liye chalao:\n"
                  << "  nvm fix \"" << srcPath << "\"\n"
                  << "  (ya seedha fix + run: nvm --fix \"" << srcPath << "\")\n";
    }
}

void printUsage() {
    std::cout << "Naag Programming Language (NVM v1.0)\n"
              << "Usage:\n"
              << "  nvm <file.ng>          Compile and run a .ng source file\n"
              << "  nvm --profile <file>   Run .ng with VM instruction/call profiler\n"
              << "  nvm init [name]        Initialize a new N.A.A.G. project\n"
              << "  nvm new <name>         Create a new N.A.A.G. project directory\n"
              << "  nvm run                Run the current project (via naag.json)\n"
              << "  nvm run <file.ngc>     Execute a compiled .ngc bytecode file\n"
              << "  nvm build              Build the current project to build/<name>.ngc\n"
              << "  nvm check [file.ng]    Type/syntax-check project or file without running\n"
              << "  nvm clean              Remove build/*.ngc artifacts\n"
              << "  nvm compile <file.ng>  Compile .ng source to .ngc bytecode\n"
              << "  nvm pkg <subcommand>   Manage packages (init, add, remove, install, list, verify, search, info, publish, owner, login, logout)\n"
              << "  nvm fix <file.ng>      Auto-fix common syntax errors in .ng\n"
              << "  nvm --fix <file.ng>    Auto-fix syntax errors and run immediately\n"
              << "  nvm debug <file.ng>    Launch interactive CLI debugger\n"
              << "  nvm --dap              Start VS Code Debug Adapter (DAP)\n";
}

void printKeywords() {
    std::cout << "Naag 1.0.0 Keywords & Builtins:\n"
              << "  shuru { ... } khatam   Program block (optional in REPL/scripts)\n"
              << "  dikha(expr)            Print output\n"
              << "  puch(prompt)           Read input as text\n"
              << "  agar / nahi_to / warna if / else if / else\n"
              << "  jab_tak / bas_kar / agla  while / break / continue\n"
              << "  har_ek x in list       for-each loop\n"
              << "  bar_bar N { ... }      repeat N times\n"
              << "  kaam fn(a) { wapas a } define function / return\n"
              << "  try { ... } pakdo (e)  exception handling\n"
              << "  lao \"module\"           import (math_box, file_box, table, web, game, ml_box,\n"
              << "                         ai_box, json_box, system, text_box, awaz, hardware)\n"
              << "  sahi / galat / khali   true / false / null\n"
              << "  and / or / not         logical operators\n";
}

bool startsWithKeyword(const std::string& s, const std::string& kw) {
    if (s.rfind(kw, 0) != 0) return false;
    if (s.size() == kw.size()) return true;
    char next = s[kw.size()];
    return !(std::isalnum(static_cast<unsigned char>(next)) || next == '_');
}

} // namespace

int runRepl() {
    std::cout << "Naag 1.0.0 (C++17 NVM) [MSC/GCC 64-bit] on win32\n"
              << "Type \"help\", \"keywords\", or \"exit\" for more information.\n";
    naag::NVM vm;
    bool firstRun = true;
    std::string preamble;
    std::string buffer;
    int braceDepth = 0;

    while (true) {
        std::cout << (braceDepth > 0 ? "... " : ">>> ") << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) {
            std::cout << "\n";
            break;
        }
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::string trimmed = line;
        size_t firstNonWs = trimmed.find_first_not_of(" \t");
        if (firstNonWs != std::string::npos) {
            trimmed = trimmed.substr(firstNonWs);
        } else {
            trimmed.clear();
        }

        if (braceDepth == 0 && (trimmed == "exit" || trimmed == "exit()" ||
                                trimmed == "quit" || trimmed == "quit()" ||
                                trimmed == "khatam")) {
            break;
        }
        if (braceDepth == 0 && (trimmed == "help" || trimmed == "help()")) {
            printUsage();
            continue;
        }
        if (braceDepth == 0 && (trimmed == "keywords" || trimmed == "keywords()")) {
            printKeywords();
            continue;
        }
        if (braceDepth == 0 && trimmed.empty()) {
            continue;
        }

        bool inStr = false;
        for (size_t i = 0; i < line.size(); ++i) {
            char c = line[i];
            if (inStr) {
                if (c == '\\' && i + 1 < line.size()) { ++i; continue; }
                if (c == '"') inStr = false;
                continue;
            }
            if (c == '/' && i + 1 < line.size() && line[i + 1] == '/') break;
            if (c == '"') inStr = true;
            else if (c == '{') ++braceDepth;
            else if (c == '}') --braceDepth;
        }
        buffer += line + "\n";
        if (braceDepth > 0) {
            continue;
        }
        braceDepth = 0;

        std::string bufTrim = buffer;
        size_t bStart = bufTrim.find_first_not_of(" \t\r\n");
        if (bStart != std::string::npos) {
            bufTrim = bufTrim.substr(bStart);
        }

        bool isDecl = startsWithKeyword(bufTrim, "kaam") || startsWithKeyword(bufTrim, "lao");
        std::string fullSource = preamble.empty() ? buffer : (preamble + "\n" + buffer);

        try {
            naag::Lexer lexer(fullSource);
            auto tokens = lexer.tokenize();
            naag::Compiler compiler(std::move(tokens));
            naag::BytecodeChunk chunk = compiler.compile();

            // Auto-print bare expression results in REPL (unless already printed or assigned)
            if (!isDecl && !startsWithKeyword(bufTrim, "dikha") &&
                chunk.code.size() >= 2 &&
                chunk.code[chunk.code.size() - 1].op == naag::OpCode::OP_HALT &&
                chunk.code[chunk.code.size() - 2].op == naag::OpCode::OP_POP) {
                chunk.code[chunk.code.size() - 2].op = naag::OpCode::OP_PRINT;
            }

            vm.execute(chunk, firstRun);
            firstRun = false;
            if (isDecl) {
                if (!preamble.empty()) preamble += "\n";
                preamble += buffer;
            }
        } catch (const std::exception& ex) {
            std::cerr << ex.what() << "\n";
        }
        buffer.clear();
    }
    return 0;
}

int main(int argc, char* argv[]) {
    try {
        if (argc < 2) {
            return runRepl();
        }

        std::string arg1 = argv[1];
        if (arg1 == "--help" || arg1 == "-h" || arg1 == "help") {
            printUsage();
            return 0;
        }
        if (arg1 == "--version" || arg1 == "-v") {
            std::cout << "Naag 1.0.0 (NVM v1.0.0)\n";
            return 0;
        }

        if (arg1 == "--dap") {
            return naag::runDapServer();
        }

        if (arg1 == "debug") {
            if (argc != 3) {
                std::cerr << "Error: 'nvm debug <file.ng>' mein file ka naam do.\n";
                return 1;
            }
            std::string srcPath = argv[2];
            setScriptDirFromPath(srcPath);
            std::string source = readFileText(srcPath);
            naag::Lexer lexer(source);
            auto tokens = lexer.tokenize();
            naag::Compiler compiler(std::move(tokens));
            naag::BytecodeChunk chunk = compiler.compile();
            naag::runCliDebugger(srcPath, source, chunk);
            return 0;
        }

        if (arg1 == "fix" || arg1 == "--fix") {
            if (argc != 3) {
                std::cerr << "Error: 'nvm " << arg1 << " <file.ng>' mein file ka naam do.\n";
                return 1;
            }
            std::string srcPath = argv[2];
            setScriptDirFromPath(srcPath);
            std::string source = readFileText(srcPath);
            naag::AutoFixResult res = naag::autoFixNaagSource(source);
            if (res.changed) {
                writeFileText(srcPath, res.fixedSource);
                std::cout << "Auto-Fix complete (" << res.fixesApplied.size() << " fixes):\n";
                for (const auto& f : res.fixesApplied) {
                    std::cout << "  - " << f << "\n";
                }
                source = res.fixedSource;
            } else {
                std::cout << "Koi common syntax error nahi mila: " << srcPath << "\n";
            }

            try {
                naag::Lexer lexer(source);
                auto tokens = lexer.tokenize();
                naag::Compiler compiler(std::move(tokens), naag::StdLib::getScriptDir());
                naag::BytecodeChunk chunk = compiler.compile();
                if (arg1 == "--fix") {
                    naag::NVM vm;
                    vm.execute(chunk);
                } else {
                    std::cout << "Verify OK: Ab '" << srcPath << "' bilkul sahi compile ho raha hai!\n";
                }
            } catch (const std::exception& ex) {
                printErrorWithSourcePointer(ex.what(), source, "");
                return 1;
            }
            return 0;
        }

        if (arg1 == "compile") {
            if (argc != 3) {
                std::cerr << "Error: 'nvm compile <file.ng>' mein file ka naam do.\n";
                return 1;
            }
            std::string srcPath = argv[2];
            setScriptDirFromPath(srcPath);
            std::string source = readFileText(srcPath);
            try {
                naag::Lexer lexer(source);
                auto tokens = lexer.tokenize();
                naag::Compiler compiler(std::move(tokens), naag::StdLib::getScriptDir());
                naag::BytecodeChunk chunk = compiler.compile();

                std::string outPath = makeNgcPath(srcPath);
                naag::Serializer::writeToFile(chunk, outPath);
                std::cout << "Compile ho gaya: " << outPath << "\n";
                return 0;
            } catch (const std::exception& ex) {
                printErrorWithSourcePointer(ex.what(), source, srcPath);
                return 1;
            }
        }

        if (arg1 == "init" || arg1 == "new") {
            if (argc == 2 && arg1 == "init") {
                std::filesystem::path cwd = std::filesystem::current_path();
                return naag::initProject(cwd.string(), cwd.filename().string());
            }
            if (argc != 3) {
                std::cerr << "Error: 'nvm " << arg1 << " <project_name>' mein project ka naam do.\n";
                return 1;
            }
            return naag::initProject(argv[2], argv[2]);
        }

        if (arg1 == "build" && argc == 2) {
            std::filesystem::path cwd = std::filesystem::current_path();
            naag::ProjectManifest m = naag::loadProjectManifest(cwd.string());
            std::filesystem::path entryPath = cwd / m.entry;
            if (!std::filesystem::exists(entryPath)) {
                throw std::runtime_error("Project entry point nahi mila: " + entryPath.string());
            }
            std::string source = readFileText(entryPath.string());
            try {
                naag::Lexer lexer(source);
                auto tokens = lexer.tokenize();
                naag::Compiler compiler(std::move(tokens), naag::StdLib::getScriptDir());
                naag::BytecodeChunk chunk = compiler.compile();
                std::filesystem::create_directories(cwd / "build");
                std::filesystem::path outPath = cwd / "build" / (m.name + ".ngc");
                naag::Serializer::writeToFile(chunk, outPath.string());
                std::cout << "Build succeeded: " << outPath.string() << "\n";
                return 0;
            } catch (const std::exception& ex) {
                printErrorWithSourcePointer(ex.what(), source, entryPath.string());
                return 1;
            }
        }

        if (arg1 == "check") {
            std::string targetPath;
            if (arg1 == "--profile" && argc == 3) {
            std::string srcPath = argv[2];
            setScriptDirFromPath(srcPath);
            std::string source = readFileText(srcPath);
            naag::Lexer lexer(source);
            auto tokens = lexer.tokenize();
            naag::Compiler compiler(std::move(tokens), naag::StdLib::getScriptDir());
            naag::BytecodeChunk chunk = compiler.compile();
            naag::NVM vm;
            vm.setProfilingEnabled(true);
            vm.execute(chunk);
            vm.printProfileReport();
            return 0;
        }

        if (argc == 2) {
                std::filesystem::path cwd = std::filesystem::current_path();
                naag::ProjectManifest m = naag::loadProjectManifest(cwd.string());
                targetPath = (cwd / m.entry).string();
            } else if (argc == 3) {
                targetPath = argv[2];
            } else {
                std::cerr << "Error: Usage: nvm check [file.ng]\n";
                return 1;
            }
            std::string source = readFileText(targetPath);
            try {
                naag::Lexer lexer(source);
                auto tokens = lexer.tokenize();
                naag::Compiler compiler(std::move(tokens), naag::StdLib::getScriptDir());
                compiler.compile();
                std::cout << "Check OK: " << targetPath << "\n";
                return 0;
            } catch (const std::exception& ex) {
                printErrorWithSourcePointer(ex.what(), source, targetPath);
                return 1;
            }
        }

        if (arg1 == "clean" && argc == 2) {
            return naag::cleanProject(std::filesystem::current_path().string());
        }

        if (arg1 == "pkg") {
            if (argc < 3) {
                std::cerr << "Error: Usage: nvm pkg <init|add|remove|install|list|verify|search|info|publish|owner|login|logout> [args]\n";
                return 1;
            }
            std::string sub = argv[2];
            std::string cwd = std::filesystem::current_path().string();
            if (sub == "init") {
                if (argc == 3) {
                    std::filesystem::path p(cwd);
                    return naag::pkgInit(cwd, p.filename().string());
                }
                return naag::pkgInit(argv[3], argv[3]);
            }
            if (sub == "add" && argc >= 4) {
                bool isDev = (argc >= 5 && std::string(argv[4]) == "--dev");
                return naag::pkgAdd(cwd, argv[3], isDev);
            }
            if (sub == "remove" && argc == 4) return naag::pkgRemove(cwd, argv[3]);
            if (sub == "install" && argc == 3) return naag::pkgInstall(cwd);
            if (sub == "install" && argc == 4) return naag::pkgInstallRemote(cwd, argv[3]);
            if (sub == "list" && argc == 3) return naag::pkgList(cwd);
            if (sub == "verify" && argc == 3) return naag::pkgVerify(cwd);
            if (sub == "search" && argc == 4) return naag::pkgSearch(argv[3]);
            if (sub == "info" && argc == 4) return naag::pkgInfo(argv[3]);
            if (sub == "publish") {
                std::vector<std::string> extra;
                for (int i = 3; i < argc; ++i) extra.emplace_back(argv[i]);
                return naag::pkgPublish(cwd, extra);
            }
            if (sub == "owner" && argc >= 5) {
                std::vector<std::string> args;
                for (int i = 3; i < argc; ++i) args.emplace_back(argv[i]);
                return naag::pkgOwner(args);
            }
            if (sub == "login") {
                std::vector<std::string> args;
                for (int i = 3; i < argc; ++i) args.emplace_back(argv[i]);
                return naag::pkgLogin(args);
            }
            if (sub == "logout" && argc == 3) return naag::pkgLogout();
            std::cerr << "Error: Invalid 'nvm pkg' subcommand or arguments.\n";
            return 1;
        }

        if (arg1 == "run") {
            if (arg1 == "--profile" && argc == 3) {
            std::string srcPath = argv[2];
            setScriptDirFromPath(srcPath);
            std::string source = readFileText(srcPath);
            naag::Lexer lexer(source);
            auto tokens = lexer.tokenize();
            naag::Compiler compiler(std::move(tokens), naag::StdLib::getScriptDir());
            naag::BytecodeChunk chunk = compiler.compile();
            naag::NVM vm;
            vm.setProfilingEnabled(true);
            vm.execute(chunk);
            vm.printProfileReport();
            return 0;
        }

        if (argc == 2) {
                std::filesystem::path cwd = std::filesystem::current_path();
                naag::ProjectManifest m = naag::loadProjectManifest(cwd.string());
                std::filesystem::path entryPath = cwd / m.entry;
                if (!std::filesystem::exists(entryPath)) {
                    throw std::runtime_error("Project entry point nahi mila: " + entryPath.string());
                }
                setScriptDirFromPath(entryPath.string());
                std::string source = readFileText(entryPath.string());
                naag::BytecodeChunk chunk;
                try {
                    naag::Lexer lexer(source);
                    auto tokens = lexer.tokenize();
                    naag::Compiler compiler(std::move(tokens), naag::StdLib::getScriptDir());
                    chunk = compiler.compile();
                } catch (const std::exception& ex) {
                    printErrorWithSourcePointer(ex.what(), source, entryPath.string());
                    return 1;
                }
                naag::NVM vm;
                vm.execute(chunk);
                return 0;
            }
            if (argc != 3) {
                std::cerr << "Error: 'nvm run <file.ngc>' mein .ngc file ka naam do.\n";
                return 1;
            }
            std::string ngcPath = argv[2];
            setScriptDirFromPath(ngcPath);
            naag::BytecodeChunk chunk = naag::Serializer::readFromFile(ngcPath);
            naag::NVM vm;
            vm.execute(chunk);
            return 0;
        }

        if (arg1 == "--profile" && argc == 3) {
            std::string srcPath = argv[2];
            setScriptDirFromPath(srcPath);
            std::string source = readFileText(srcPath);
            naag::Lexer lexer(source);
            auto tokens = lexer.tokenize();
            naag::Compiler compiler(std::move(tokens), naag::StdLib::getScriptDir());
            naag::BytecodeChunk chunk = compiler.compile();
            naag::NVM vm;
            vm.setProfilingEnabled(true);
            vm.execute(chunk);
            vm.printProfileReport();
            return 0;
        }

        if (argc == 2) {
            std::string srcPath = arg1;
            setScriptDirFromPath(srcPath);
            std::string source = readFileText(srcPath);
            naag::BytecodeChunk chunk;
            try {
                naag::Lexer lexer(source);
                auto tokens = lexer.tokenize();
                naag::Compiler compiler(std::move(tokens), naag::StdLib::getScriptDir());
                chunk = compiler.compile();
            } catch (const std::exception& ex) {
                printErrorWithSourcePointer(ex.what(), source, srcPath);
                return 1;
            }

            naag::NVM vm;
            vm.execute(chunk);
            return 0;
        }

        printUsage();
        return 1;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << "\n";
        return 1;
    }
}
