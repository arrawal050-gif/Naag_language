#include "autofix.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace naag {

namespace {

std::string trimCopy(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string firstWord(const std::string& s) {
    std::string t = trimCopy(s);
    size_t i = 0;
    while (i < t.size() && (std::isalnum(static_cast<unsigned char>(t[i])) || t[i] == '_')) {
        ++i;
    }
    return t.substr(0, i);
}

size_t findCommentStart(const std::string& line) {
    bool inStr = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '\\' && inStr) {
            ++i;
            continue;
        }
        if (c == '"') {
            inStr = !inStr;
        } else if (!inStr && c == '/' && i + 1 < line.size() && line[i + 1] == '/') {
            return i;
        }
    }
    return std::string::npos;
}

} // namespace

AutoFixResult autoFixNaagSource(const std::string& source) {
    AutoFixResult result;

    std::string text = source;
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text = text.substr(3);
    }

    std::vector<std::string> lines;
    {
        std::istringstream iss(text);
        std::string line;
        while (std::getline(iss, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            lines.push_back(std::move(line));
        }
        if (!text.empty() && text.back() == '\n') {
            // keep clean line list
        }
    }

    int braceBalance = 0;
    bool sawShuru = false;
    bool sawKhatam = false;

    for (size_t idx = 0; idx < lines.size(); ++idx) {
        int lineNum = static_cast<int>(idx + 1);
        std::string& line = lines[idx];

        size_t commentPos = findCommentStart(line);
        std::string codePart = (commentPos == std::string::npos) ? line : line.substr(0, commentPos);
        std::string commentPart = (commentPos == std::string::npos) ? "" : line.substr(commentPos);

        // Trim trailing whitespace on codePart for clean insertion
        size_t codeEnd = codePart.size();
        while (codeEnd > 0 && (codePart[codeEnd - 1] == ' ' || codePart[codeEnd - 1] == '\t')) {
            --codeEnd;
        }
        std::string trailingWs = codePart.substr(codeEnd);
        codePart = codePart.substr(0, codeEnd);

        // 1. Check unclosed string literal on this line
        bool inStr = false;
        for (size_t i = 0; i < codePart.size(); ++i) {
            if (codePart[i] == '\\' && inStr) {
                ++i;
                continue;
            }
            if (codePart[i] == '"') {
                inStr = !inStr;
            }
        }
        if (inStr) {
            if (!codePart.empty() && codePart.back() == ')') {
                codePart.insert(codePart.size() - 1, "\"");
            } else {
                codePart.push_back('"');
            }
            result.changed = true;
            result.fixesApplied.push_back("Line " + std::to_string(lineNum) +
                                          ": Missing closing '\"' add kiya.");
        }

        // 2. Check paren () and bracket [] balance on this line
        int parenBal = 0;
        int bracketBal = 0;
        inStr = false;
        for (size_t i = 0; i < codePart.size(); ++i) {
            char c = codePart[i];
            if (c == '\\' && inStr) {
                ++i;
                continue;
            }
            if (c == '"') {
                inStr = !inStr;
            } else if (!inStr) {
                if (c == '(') ++parenBal;
                else if (c == ')') --parenBal;
                else if (c == '[') ++bracketBal;
                else if (c == ']') --bracketBal;
            }
        }
        if (bracketBal > 0) {
            codePart.append(static_cast<size_t>(bracketBal), ']');
            result.changed = true;
            result.fixesApplied.push_back("Line " + std::to_string(lineNum) +
                                          ": Missing ']' add kiya.");
        }
        if (parenBal > 0) {
            // If line ends with '{', insert ')' before '{'
            if (!codePart.empty() && codePart.back() == '{') {
                codePart.pop_back();
                while (!codePart.empty() && codePart.back() == ' ') codePart.pop_back();
                codePart.append(static_cast<size_t>(parenBal), ')');
                codePart += " {";
            } else {
                codePart.append(static_cast<size_t>(parenBal), ')');
            }
            result.changed = true;
            result.fixesApplied.push_back("Line " + std::to_string(lineNum) +
                                          ": Missing ')' add kiya.");
        }

        // 3. Check missing '{' on block-opening lines
        std::string fw = firstWord(codePart);
        if (fw == "shuru") sawShuru = true;
        if (fw == "khatam" || trimCopy(codePart).find("khatam") != std::string::npos) {
            sawKhatam = true;
        }
        bool needsBrace = (fw == "shuru" || fw == "agar" || fw == "nahi_to" ||
                           fw == "warna" || fw == "jab_tak" || fw == "har_ek" ||
                           fw == "kaam" || fw == "try" || fw == "pakdo");
        if (needsBrace && codePart.find('{') == std::string::npos) {
            bool nextHasBrace = false;
            for (size_t k = idx + 1; k < lines.size(); ++k) {
                std::string nt = trimCopy(lines[k]);
                if (nt.empty() || nt.rfind("//", 0) == 0) continue;
                if (nt.front() == '{') nextHasBrace = true;
                break;
            }
            if (!nextHasBrace) {
                codePart += " {";
                result.changed = true;
                result.fixesApplied.push_back("Line " + std::to_string(lineNum) +
                                              ": '" + fw + "' ke baad missing '{' add kiya.");
            }
        }

        // Update brace balance
        inStr = false;
        for (size_t i = 0; i < codePart.size(); ++i) {
            char c = codePart[i];
            if (c == '\\' && inStr) {
                ++i;
                continue;
            }
            if (c == '"') inStr = !inStr;
            else if (!inStr) {
                if (c == '{') ++braceBalance;
                else if (c == '}') --braceBalance;
            }
        }

        line = codePart + (commentPart.empty() ? "" : (trailingWs.empty() ? " " : trailingWs) + commentPart);
    }

    // 4. Close any unclosed '{' at EOF
    if (braceBalance > 0) {
        if (sawKhatam && !lines.empty()) {
            // Insert missing '}' before 'khatam'
            for (size_t i = lines.size(); i > 0; --i) {
                if (lines[i - 1].find("khatam") != std::string::npos) {
                    std::string closing(static_cast<size_t>(braceBalance), '}');
                    lines.insert(lines.begin() + static_cast<long long>(i - 1), closing);
                    break;
                }
            }
        } else {
            for (int b = 0; b < braceBalance; ++b) {
                lines.push_back("}");
            }
        }
        result.changed = true;
        result.fixesApplied.push_back("End of file: " + std::to_string(braceBalance) +
                                      " missing '}' add kiya.");
    }

    // 5. Add missing 'khatam' if 'shuru' was present
    if (sawShuru && !sawKhatam) {
        if (!lines.empty() && trimCopy(lines.back()) == "}") {
            lines.back() = "} khatam";
        } else {
            lines.push_back("khatam");
        }
        result.changed = true;
        result.fixesApplied.push_back("End of file: Missing 'khatam' add kiya.");
    }

    std::ostringstream out;
    for (size_t i = 0; i < lines.size(); ++i) {
        out << lines[i];
        if (i + 1 < lines.size()) out << "\n";
    }
    if (!source.empty() && source.back() == '\n') {
        out << "\n";
    }
    result.fixedSource = out.str();
    return result;
}

} // namespace naag
