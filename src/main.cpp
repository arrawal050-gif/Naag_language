#include "autofix.hpp"
#include "bytecode.hpp"
#include "compiler.hpp"
#include "dap.hpp"
#include "serializer.hpp"
#include "token.hpp"
#include "vm.hpp"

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
              << "  nvm compile <file.ng>  Compile .ng source to .ngc bytecode\n"
              << "  nvm run <file.ngc>     Execute a compiled .ngc bytecode file\n"
              << "  nvm fix <file.ng>      Auto-fix common syntax errors in .ng\n"
              << "  nvm --fix <file.ng>    Auto-fix syntax errors and run immediately\n"
              << "  nvm debug <file.ng>    Launch interactive CLI debugger\n"
              << "  nvm --dap              Start VS Code Debug Adapter (DAP)\n";
}

} // namespace

int runRepl() {
    std::cout << "Naag Interactive Playground (v1.0) — 'exit' likho band karne ke liye, 'help' madad ke liye.\n";
    naag::NVM vm;
    bool firstRun = true;
    std::string buffer;
    int braceDepth = 0;

    while (true) {
        std::cout << (braceDepth > 0 ? "...   " : "naag> ") << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) {
            break;
        }
        if (braceDepth == 0 && (line == "exit" || line == "quit" || line == "khatam")) {
            break;
        }
        if (braceDepth == 0 && line == "help") {
            printUsage();
            continue;
        }
        if (braceDepth == 0 && line.empty()) {
            continue;
        }

        for (char c : line) {
            if (c == '{') ++braceDepth;
            else if (c == '}') --braceDepth;
        }
        buffer += line + "\n";
        if (braceDepth > 0) {
            continue;
        }
        braceDepth = 0;

        try {
            naag::Lexer lexer(buffer);
            auto tokens = lexer.tokenize();
            naag::Compiler compiler(std::move(tokens));
            naag::BytecodeChunk chunk = compiler.compile();
            vm.execute(chunk, firstRun);
            firstRun = false;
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

        if (arg1 == "--dap") {
            return naag::runDapServer();
        }

        if (arg1 == "debug") {
            if (argc != 3) {
                std::cerr << "Error: 'nvm debug <file.ng>' mein file ka naam do.\n";
                return 1;
            }
            std::string srcPath = argv[2];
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
                naag::Compiler compiler(std::move(tokens));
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
            std::string source = readFileText(srcPath);
            try {
                naag::Lexer lexer(source);
                auto tokens = lexer.tokenize();
                naag::Compiler compiler(std::move(tokens));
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

        if (arg1 == "run") {
            if (argc != 3) {
                std::cerr << "Error: 'nvm run <file.ngc>' mein .ngc file ka naam do.\n";
                return 1;
            }
            std::string ngcPath = argv[2];
            naag::BytecodeChunk chunk = naag::Serializer::readFromFile(ngcPath);
            naag::NVM vm;
            vm.execute(chunk);
            return 0;
        }

        if (argc == 2) {
            std::string srcPath = arg1;
            std::string source = readFileText(srcPath);
            naag::BytecodeChunk chunk;
            try {
                naag::Lexer lexer(source);
                auto tokens = lexer.tokenize();
                naag::Compiler compiler(std::move(tokens));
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
