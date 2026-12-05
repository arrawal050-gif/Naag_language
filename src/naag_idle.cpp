#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <richedit.h>
#include <shellapi.h>

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace {

constexpr int IDI_APP_ICON          = 101;

constexpr int IDM_FILE_NEW          = 1001;
constexpr int IDM_FILE_OPEN         = 1002;
constexpr int IDM_FILE_SAVE         = 1003;
constexpr int IDM_FILE_SAVEAS       = 1004;
constexpr int IDM_FILE_EXIT         = 1005;

constexpr int IDM_EDIT_UNDO         = 2001;
constexpr int IDM_EDIT_CUT          = 2002;
constexpr int IDM_EDIT_COPY         = 2003;
constexpr int IDM_EDIT_PASTE        = 2004;
constexpr int IDM_EDIT_SELALL       = 2005;

constexpr int IDM_RUN_CODE          = 3001;
constexpr int IDM_RUN_COMPILE       = 3002;
constexpr int IDM_RUN_CLEAR         = 3003;

constexpr int IDM_HELP_DOCS         = 4001;
constexpr int IDM_HELP_EX_MARIO     = 4002;
constexpr int IDM_HELP_EX_WEB       = 4003;
constexpr int IDM_HELP_ABOUT        = 4004;

constexpr int IDC_SIDEBAR_HDR       = 5001;
constexpr int IDC_SIDEBAR_LIST      = 5002;
constexpr int IDC_TOOLBAR_FILE      = 5003;
constexpr int IDC_BTN_RUN           = 5004;
constexpr int IDC_BTN_COMPILE       = 5005;
constexpr int IDC_EDITOR_RICH       = 5006;
constexpr int IDC_TERM_HDR          = 5007;
constexpr int IDC_TERM_EDIT         = 5008;
constexpr int IDC_STATUS_BAR        = 5009;

constexpr UINT WM_APP_TERM_APPEND   = WM_APP + 1;
constexpr UINT WM_APP_PROC_DONE     = WM_APP + 2;

// VS Code Dark Theme Colors
constexpr COLORREF COL_BG_EDITOR    = RGB(0x1e, 0x1e, 0x1e);
constexpr COLORREF COL_BG_SIDEBAR   = RGB(0x25, 0x25, 0x26);
constexpr COLORREF COL_BG_TERMINAL  = RGB(0x18, 0x18, 0x18);
constexpr COLORREF COL_BG_STATUS    = RGB(0x00, 0x7a, 0xcc);
constexpr COLORREF COL_BG_BTN_RUN   = RGB(0x16, 0x82, 0x5d);
constexpr COLORREF COL_BG_BTN_CMP   = RGB(0x3a, 0x3d, 0x41);
constexpr COLORREF COL_FG_TEXT      = RGB(0xd4, 0xd4, 0xd4);
constexpr COLORREF COL_FG_MUTED     = RGB(0x9c, 0xdc, 0xfe);
constexpr COLORREF COL_FG_WHITE     = RGB(0xff, 0xff, 0xff);

// Syntax Highlighting Colors
constexpr COLORREF COL_SYN_DEFAULT  = RGB(0xd4, 0xd4, 0xd4);
constexpr COLORREF COL_SYN_KEYWORD  = RGB(0x56, 0x9c, 0xd6); // Control/structure
constexpr COLORREF COL_SYN_BUILTIN  = RGB(0xdc, 0xdc, 0xaa); // Built-in I/O & imports
constexpr COLORREF COL_SYN_CONST    = RGB(0x4e, 0xc9, 0xb0); // Constants & logic
constexpr COLORREF COL_SYN_STRING   = RGB(0xce, 0x91, 0x78); // Strings
constexpr COLORREF COL_SYN_COMMENT  = RGB(0x6a, 0x99, 0x55); // Comments
constexpr COLORREF COL_SYN_NUMBER   = RGB(0xb5, 0xce, 0xa8); // Numbers

HINSTANCE g_hInst = nullptr;
HMODULE g_hRichEdit = nullptr;
HWND g_mainWnd = nullptr;
HWND g_sidebarHdr = nullptr;
HWND g_sidebarList = nullptr;
HWND g_toolbarFile = nullptr;
HWND g_btnRun = nullptr;
HWND g_btnCompile = nullptr;
HWND g_editor = nullptr;
HWND g_termHdr = nullptr;
HWND g_termEdit = nullptr;
HWND g_statusBar = nullptr;

HFONT g_codeFont = nullptr;
HFONT g_termFont = nullptr;
HFONT g_uiFont = nullptr;
HFONT g_uiBoldFont = nullptr;

HBRUSH g_brSidebar = nullptr;
HBRUSH g_brTerminal = nullptr;
HBRUSH g_brStatus = nullptr;
HBRUSH g_brEditorBg = nullptr;

std::string g_exeDir;
std::string g_nvmPath;
std::string g_currentFile;
bool g_isModified = false;
bool g_isHighlighting = false;
std::atomic<bool> g_procRunning{false};
std::string g_vmStatus = "NVM v1.0.0 Ready";

struct SidebarEntry {
    std::string label;
    std::string fullPath;
};
std::vector<SidebarEntry> g_sidebarEntries;

const std::unordered_set<std::string> kControlKeywords = {
    "shuru", "khatam", "agar", "nahi_to", "warna", "jab_tak",
    "har_ek", "in", "bas_kar", "agla", "kaam", "wapas", "try", "pakdo"
};

const std::unordered_set<std::string> kBuiltinKeywords = {
    "dikha", "puch", "lao", "number", "text", "lambai", "jodo",
    "random_num", "bar_bar", "ruko", "saaf_karo", "sort_karo"
};

const std::unordered_set<std::string> kConstLogicKeywords = {
    "sahi", "galat", "khali", "and", "or", "not"
};

std::string getDirName(const std::string& path) {
    size_t pos = path.find_last_of("\\/");
    if (pos == std::string::npos) return ".";
    return path.substr(0, pos);
}

std::string getFileName(const std::string& path) {
    size_t pos = path.find_last_of("\\/");
    if (pos == std::string::npos) return path;
    return path.substr(pos + 1);
}

bool fileExists(const std::string& path) {
    DWORD attr = GetFileAttributesA(path.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
}

bool dirExists(const std::string& path) {
    DWORD attr = GetFileAttributesA(path.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY));
}

std::string toCrLf(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 32);
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\n' && (i == 0 || s[i - 1] != '\r')) {
            out.push_back('\r');
        }
        out.push_back(s[i]);
    }
    return out;
}

std::string getRichEditTextExact() {
    if (!g_editor) return "";
    GETTEXTLENGTHEX gtl{};
    gtl.flags = GTL_DEFAULT | GTL_NUMCHARS;
    gtl.codepage = CP_ACP;
    LRESULT len = SendMessageA(g_editor, EM_GETTEXTLENGTHEX, reinterpret_cast<WPARAM>(&gtl), 0);
    if (len <= 0) return "";
    std::string buf(static_cast<size_t>(len) + 2, '\0');
    GETTEXTEX gt{};
    gt.cb = static_cast<DWORD>(buf.size());
    gt.flags = GT_DEFAULT;
    gt.codepage = CP_ACP;
    LRESULT copied = SendMessageA(g_editor, EM_GETTEXTEX, reinterpret_cast<WPARAM>(&gt), reinterpret_cast<LPARAM>(&buf[0]));
    if (copied < 0) return "";
    buf.resize(static_cast<size_t>(copied));
    return buf;
}

void setRichColor(LONG start, LONG end, COLORREF color) {
    CHARRANGE cr{start, end};
    SendMessageA(g_editor, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&cr));
    CHARFORMATA cf{};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = color;
    SendMessageA(g_editor, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&cf));
}

void applySyntaxHighlighting() {
    if (!g_editor || g_isHighlighting) return;
    g_isHighlighting = true;

    CHARRANGE savedSel{};
    SendMessageA(g_editor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&savedSel));
    POINT savedScroll{};
    SendMessageA(g_editor, EM_GETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&savedScroll));

    LRESULT oldMask = SendMessageA(g_editor, EM_SETEVENTMASK, 0, 0);
    SendMessageA(g_editor, WM_SETREDRAW, FALSE, 0);

    std::string text = getRichEditTextExact();
    LONG totalLen = static_cast<LONG>(text.size());

    // Reset all text to default foreground
    setRichColor(0, totalLen, COL_SYN_DEFAULT);

    size_t i = 0;
    while (i < text.size()) {
        char c = text[i];

        // Line comment // ...
        if (c == '/' && i + 1 < text.size() && text[i + 1] == '/') {
            size_t start = i;
            while (i < text.size() && text[i] != '\r' && text[i] != '\n') {
                ++i;
            }
            setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_COMMENT);
            continue;
        }

        // String literal "..."
        if (c == '"') {
            size_t start = i++;
            while (i < text.size()) {
                if (text[i] == '\\' && i + 1 < text.size()) {
                    i += 2;
                    continue;
                }
                if (text[i] == '"') {
                    ++i;
                    break;
                }
                if (text[i] == '\r' || text[i] == '\n') break;
                ++i;
            }
            setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_STRING);
            continue;
        }

        // Number literal
        if (std::isdigit(static_cast<unsigned char>(c))) {
            size_t start = i;
            while (i < text.size() && (std::isdigit(static_cast<unsigned char>(text[i])) || text[i] == '.')) {
                ++i;
            }
            setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_NUMBER);
            continue;
        }

        // Identifier / Keyword
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            size_t start = i;
            while (i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_')) {
                ++i;
            }
            std::string word = text.substr(start, i - start);
            if (kControlKeywords.count(word)) {
                setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_KEYWORD);
            } else if (kBuiltinKeywords.count(word)) {
                setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_BUILTIN);
            } else if (kConstLogicKeywords.count(word)) {
                setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_CONST);
            }
            continue;
        }

        ++i;
    }

    SendMessageA(g_editor, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&savedSel));
    SendMessageA(g_editor, EM_SETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&savedScroll));
    SendMessageA(g_editor, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_editor, nullptr, TRUE);
    SendMessageA(g_editor, EM_SETEVENTMASK, 0, oldMask);

    g_isHighlighting = false;
}

void updateStatusAndTitle() {
    std::string name = g_currentFile.empty() ? "untitled.ng" : getFileName(g_currentFile);
    std::string modMark = g_isModified ? "*" : "";
    std::string title = modMark + name + " - Naag Studio — Official Naag IDE (NVM v1.0.0)";
    SetWindowTextA(g_mainWnd, title.c_str());

    if (g_toolbarFile) {
        std::string tabText = "  " + modMark + name + (g_currentFile.empty() ? "" : "   [" + g_currentFile + "]");
        SetWindowTextA(g_toolbarFile, tabText.c_str());
    }

    if (g_editor && g_statusBar) {
        CHARRANGE cr{};
        SendMessageA(g_editor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&cr));
        LRESULT lineIdx = SendMessageA(g_editor, EM_EXLINEFROMCHAR, 0, cr.cpMin);
        LRESULT lineStart = SendMessageA(g_editor, EM_LINEINDEX, lineIdx, 0);
        int ln = static_cast<int>(lineIdx) + 1;
        int col = static_cast<int>(cr.cpMin - static_cast<LONG>(lineStart)) + 1;

        std::ostringstream ss;
        ss << "  Naag (.ng)  |  UTF-8  |  Ln: " << ln << ", Col: " << col << "  |  " << g_vmStatus;
        SetWindowTextA(g_statusBar, ss.str().c_str());
    }
}

void appendTerminalText(const std::string& raw) {
    if (!g_termEdit) return;
    std::string text = toCrLf(raw);
    int len = GetWindowTextLengthA(g_termEdit);
    SendMessageA(g_termEdit, EM_SETSEL, static_cast<WPARAM>(len), static_cast<LPARAM>(len));
    SendMessageA(g_termEdit, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));
    int newLen = GetWindowTextLengthA(g_termEdit);
    SendMessageA(g_termEdit, EM_SETSEL, static_cast<WPARAM>(newLen), static_cast<LPARAM>(newLen));
    SendMessageA(g_termEdit, EM_SCROLLCARET, 0, 0);
}

void addNgFilesFromDir(const std::string& dir, const std::string& prefix) {
    if (!dirExists(dir)) return;
    WIN32_FIND_DATAA fd{};
    HANDLE hFind = FindFirstFileA((dir + "\\*.ng").c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            std::string full = dir + "\\" + fd.cFileName;
            bool dup = false;
            for (const auto& e : g_sidebarEntries) {
                if (e.fullPath == full) { dup = true; break; }
            }
            if (!dup) {
                g_sidebarEntries.push_back({prefix + fd.cFileName, full});
            }
        }
    } while (FindNextFileA(hFind, &fd));
    FindClose(hFind);
}

void populateSidebar() {
    if (!g_sidebarList) return;
    SendMessageA(g_sidebarList, LB_RESETCONTENT, 0, 0);
    g_sidebarEntries.clear();

    if (!g_currentFile.empty()) {
        addNgFilesFromDir(getDirName(g_currentFile), "[folder] ");
    }

    std::string exDirs[] = {
        g_exeDir + "\\..\\examples",
        g_exeDir + "\\examples"
    };
    for (const auto& d : exDirs) {
        if (dirExists(d)) {
            addNgFilesFromDir(d, "  ");
            break;
        }
    }

    for (const auto& e : g_sidebarEntries) {
        SendMessageA(g_sidebarList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(e.label.c_str()));
    }
}

bool saveCurrentFile(bool forceDialog);

bool loadFileIntoEditor(const std::string& path) {
    if (g_isModified) {
        std::string name = g_currentFile.empty() ? "untitled.ng" : getFileName(g_currentFile);
        int ans = MessageBoxA(
            g_mainWnd, ("Save changes to " + name + "?").c_str(),
            "Naag Studio", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (ans == IDCANCEL) return false;
        if (ans == IDYES && !saveCurrentFile(false)) return false;
    }

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        MessageBoxA(g_mainWnd, ("Unable to open file:\n" + path).c_str(), "Open Error", MB_OK | MB_ICONERROR);
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string content = ss.str();

    g_isHighlighting = true;
    SetWindowTextA(g_editor, content.c_str());
    SendMessageA(g_editor, EM_SETMODIFY, FALSE, 0);
    g_isHighlighting = false;

    g_currentFile = path;
    g_isModified = false;
    applySyntaxHighlighting();
    populateSidebar();
    updateStatusAndTitle();
    SetFocus(g_editor);
    return true;
}

bool writeEditorToPath(const std::string& path) {
    std::string raw = getRichEditTextExact();
    std::string normalized;
    normalized.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\r') {
            normalized.push_back('\n');
            if (i + 1 < raw.size() && raw[i + 1] == '\n') ++i;
        } else {
            normalized.push_back(raw[i]);
        }
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        MessageBoxA(g_mainWnd, ("Failed to save file:\n" + path).c_str(), "Save Error", MB_OK | MB_ICONERROR);
        return false;
    }
    out.write(normalized.data(), static_cast<std::streamsize>(normalized.size()));
    g_currentFile = path;
    g_isModified = false;
    SendMessageA(g_editor, EM_SETMODIFY, FALSE, 0);
    populateSidebar();
    updateStatusAndTitle();
    return true;
}

bool saveCurrentFile(bool forceDialog) {
    if (!forceDialog && !g_currentFile.empty()) {
        return writeEditorToPath(g_currentFile);
    }
    char fileBuf[MAX_PATH] = "untitled.ng";
    if (!g_currentFile.empty()) {
        lstrcpynA(fileBuf, g_currentFile.c_str(), MAX_PATH);
    }
    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_mainWnd;
    ofn.lpstrFilter = "Naag Source Files (*.ng)\0*.ng\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = "ng";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (GetSaveFileNameA(&ofn)) {
        return writeEditorToPath(fileBuf);
    }
    return false;
}

void newFile() {
    if (g_isModified) {
        std::string name = g_currentFile.empty() ? "untitled.ng" : getFileName(g_currentFile);
        int ans = MessageBoxA(
            g_mainWnd, ("Save changes to " + name + "?").c_str(),
            "Naag Studio", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (ans == IDCANCEL) return;
        if (ans == IDYES && !saveCurrentFile(false)) return;
    }

    const char* starter =
        "// Naag Studio — Quick Starter\n"
        "shuru {\n"
        "    naam = \"A.R. Labs\"\n"
        "    dikha(\"Namaste from \" + naam + \"!\")\n"
        "} khatam\n";

    g_isHighlighting = true;
    SetWindowTextA(g_editor, starter);
    SendMessageA(g_editor, EM_SETMODIFY, FALSE, 0);
    g_isHighlighting = false;

    g_currentFile.clear();
    g_isModified = false;
    applySyntaxHighlighting();
    updateStatusAndTitle();
    SetFocus(g_editor);
}

void openFileDialog() {
    char fileBuf[MAX_PATH] = "";
    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_mainWnd;
    ofn.lpstrFilter = "Naag Source Files (*.ng)\0*.ng\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameA(&ofn)) {
        loadFileIntoEditor(fileBuf);
    }
}

void runNvmInTerminal(bool compileOnly) {
    if (g_procRunning.load()) {
        appendTerminalText("[Info] A Naag process is already running...\n");
        return;
    }
    if (!saveCurrentFile(false)) {
        return;
    }
    if (!fileExists(g_nvmPath)) {
        appendTerminalText("[Error] nvm.exe not found at: " + g_nvmPath + "\n");
        return;
    }

    g_vmStatus = compileOnly ? "Compiling..." : "Running...";
    updateStatusAndTitle();

    std::string header = compileOnly
        ? "\n> nvm compile \"" + g_currentFile + "\"\n"
        : "\n> nvm \"" + g_currentFile + "\"\n";
    appendTerminalText(header);

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE stdoutRead = nullptr, stdoutWrite = nullptr;
    if (!CreatePipe(&stdoutRead, &stdoutWrite, &sa, 0)) {
        appendTerminalText("[Error] Failed to create output pipe.\n");
        g_vmStatus = "NVM v1.0.0 Ready";
        updateStatusAndTitle();
        return;
    }
    SetHandleInformation(stdoutRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = stdoutWrite;
    si.hStdError = stdoutWrite;

    PROCESS_INFORMATION pi{};
    std::string args = compileOnly ? ("compile \"" + g_currentFile + "\"") : ("\"" + g_currentFile + "\"");
    std::string cmd = "\"" + g_nvmPath + "\" " + args;
    std::vector<char> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back('\0');
    std::string workDir = getDirName(g_currentFile);

    BOOL ok = CreateProcessA(
        nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, workDir.c_str(), &si, &pi);

    CloseHandle(stdoutWrite);

    if (!ok) {
        CloseHandle(stdoutRead);
        appendTerminalText("[Error] Could not start nvm.exe\n");
        g_vmStatus = "NVM v1.0.0 Ready";
        updateStatusAndTitle();
        return;
    }

    g_procRunning = true;
    std::thread([stdoutRead, hProc = pi.hProcess, hThread = pi.hThread]() {
        char buf[2048];
        DWORD bytesRead = 0;
        while (ReadFile(stdoutRead, buf, sizeof(buf) - 1, &bytesRead, nullptr) && bytesRead > 0) {
            buf[bytesRead] = '\0';
            std::string* msg = new std::string(buf, bytesRead);
            if (!PostMessageA(g_mainWnd, WM_APP_TERM_APPEND, 0, reinterpret_cast<LPARAM>(msg))) {
                delete msg;
                break;
            }
        }
        WaitForSingleObject(hProc, INFINITE);
        DWORD exitCode = 0;
        GetExitCodeProcess(hProc, &exitCode);
        CloseHandle(stdoutRead);
        CloseHandle(hProc);
        CloseHandle(hThread);
        PostMessageA(g_mainWnd, WM_APP_PROC_DONE, static_cast<WPARAM>(exitCode), 0);
    }).detach();
}

void openDocumentation() {
    std::string candidates[] = {
        g_exeDir + "\\..\\Doc\\docs.html",
        g_exeDir + "\\Doc\\docs.html",
        "D:\\AR_Labs_Site\\dist\\docs.html",
        g_exeDir + "\\..\\README.md"
    };
    for (const auto& p : candidates) {
        if (fileExists(p)) {
            ShellExecuteA(nullptr, "open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
    }
    ShellExecuteA(nullptr, "open", "https://ar-labs-theta.vercel.app/docs", nullptr, nullptr, SW_SHOWNORMAL);
}

void loadBuiltInExample(const char* relName) {
    std::string candidates[] = {
        g_exeDir + "\\..\\examples\\" + relName,
        g_exeDir + "\\examples\\" + relName
    };
    for (const auto& p : candidates) {
        if (fileExists(p)) {
            loadFileIntoEditor(p);
            return;
        }
    }
    MessageBoxA(g_mainWnd, (std::string("Example not found: ") + relName).c_str(), "Naag Studio", MB_OK | MB_ICONWARNING);
}

HMENU createStudioMenu() {
    HMENU hBar = CreateMenu();

    HMENU hFile = CreatePopupMenu();
    AppendMenuA(hFile, MF_STRING, IDM_FILE_NEW, "New File\tCtrl+N");
    AppendMenuA(hFile, MF_STRING, IDM_FILE_OPEN, "Open .ng File...\tCtrl+O");
    AppendMenuA(hFile, MF_STRING, IDM_FILE_SAVE, "Save\tCtrl+S");
    AppendMenuA(hFile, MF_STRING, IDM_FILE_SAVEAS, "Save As...");
    AppendMenuA(hFile, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hFile, MF_STRING, IDM_FILE_EXIT, "Exit\tAlt+F4");
    AppendMenuA(hBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hFile), "&File");

    HMENU hEdit = CreatePopupMenu();
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_UNDO, "Undo\tCtrl+Z");
    AppendMenuA(hEdit, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_CUT, "Cut\tCtrl+X");
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_COPY, "Copy\tCtrl+C");
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_PASTE, "Paste\tCtrl+V");
    AppendMenuA(hEdit, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_SELALL, "Select All\tCtrl+A");
    AppendMenuA(hBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hEdit), "&Edit");

    HMENU hRun = CreatePopupMenu();
    AppendMenuA(hRun, MF_STRING, IDM_RUN_CODE, "Run Code\tF5");
    AppendMenuA(hRun, MF_STRING, IDM_RUN_COMPILE, "Compile to .ngc\tCtrl+B");
    AppendMenuA(hRun, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hRun, MF_STRING, IDM_RUN_CLEAR, "Clear Terminal");
    AppendMenuA(hBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hRun), "&Run");

    HMENU hHelp = CreatePopupMenu();
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_DOCS, "Open Documentation (docs.html)");
    AppendMenuA(hHelp, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_EX_MARIO, "Load Example: 2D Mario Game");
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_EX_WEB, "Load Example: Web Server");
    AppendMenuA(hHelp, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_ABOUT, "About Naag Studio");
    AppendMenuA(hBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hHelp), "&Help");

    return hBar;
}

void layoutWindow(int w, int h) {
    const int sidebarW = 220;
    const int toolbarH = 38;
    const int statusH = 24;
    const int termTotalH = 180;
    const int termHdrH = 24;
    const int sideHdrH = 28;

    int contentH = h - statusH;
    if (contentH < 120) contentH = 120;

    int rightX = sidebarW;
    int rightW = (w > sidebarW) ? (w - sidebarW) : 0;
    int editorH = contentH - toolbarH - termTotalH;
    if (editorH < 80) editorH = 80;
    int termY = toolbarH + editorH;

    if (g_sidebarHdr) MoveWindow(g_sidebarHdr, 0, 0, sidebarW, sideHdrH, TRUE);
    if (g_sidebarList) MoveWindow(g_sidebarList, 0, sideHdrH, sidebarW, contentH - sideHdrH, TRUE);

    int btnW = 110;
    int cmpW = 120;
    int pad = 6;
    int tabW = rightW - btnW - cmpW - pad * 4;
    if (tabW < 60) tabW = 60;

    if (g_toolbarFile) MoveWindow(g_toolbarFile, rightX, 0, tabW + pad, toolbarH, TRUE);
    if (g_btnRun) MoveWindow(g_btnRun, rightX + tabW + pad * 2, 5, btnW, toolbarH - 10, TRUE);
    if (g_btnCompile) MoveWindow(g_btnCompile, rightX + tabW + btnW + pad * 3, 5, cmpW, toolbarH - 10, TRUE);

    if (g_editor) MoveWindow(g_editor, rightX, toolbarH, rightW, editorH, TRUE);
    if (g_termHdr) MoveWindow(g_termHdr, rightX, termY, rightW, termHdrH, TRUE);
    if (g_termEdit) MoveWindow(g_termEdit, rightX, termY + termHdrH, rightW, termTotalH - termHdrH, TRUE);

    if (g_statusBar) MoveWindow(g_statusBar, 0, h - statusH, w, statusH, TRUE);
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_mainWnd = hwnd;

            g_sidebarHdr = CreateWindowExA(
                0, "STATIC", "  EXPLORER — .NG FILES",
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                0, 0, 220, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SIDEBAR_HDR)), g_hInst, nullptr);
            SendMessageA(g_sidebarHdr, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);

            g_sidebarList = CreateWindowExA(
                0, "LISTBOX", "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                0, 28, 220, 400, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SIDEBAR_LIST)), g_hInst, nullptr);
            SendMessageA(g_sidebarList, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);

            g_toolbarFile = CreateWindowExA(
                0, "STATIC", "  untitled.ng",
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                220, 0, 400, 38, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TOOLBAR_FILE)), g_hInst, nullptr);
            SendMessageA(g_toolbarFile, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);

            g_btnRun = CreateWindowExA(
                0, "BUTTON", "> Run (F5)",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                600, 5, 110, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_RUN)), g_hInst, nullptr);
            SendMessageA(g_btnRun, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);

            g_btnCompile = CreateWindowExA(
                0, "BUTTON", "Compile .ngc",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                720, 5, 120, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_COMPILE)), g_hInst, nullptr);
            SendMessageA(g_btnCompile, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);

            const char* richClass = g_hRichEdit ? "RICHEDIT50W" : "EDIT";
            g_editor = CreateWindowExA(
                0, richClass, "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
                    ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN,
                220, 38, 600, 360, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EDITOR_RICH)), g_hInst, nullptr);
            SendMessageA(g_editor, WM_SETFONT, reinterpret_cast<WPARAM>(g_codeFont), TRUE);
            if (g_hRichEdit) {
                SendMessageA(g_editor, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
                SendMessageA(g_editor, EM_SETBKGNDCOLOR, 0, static_cast<LPARAM>(COL_BG_EDITOR));
                SendMessageA(g_editor, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE);
                CHARFORMATA cf{};
                cf.cbSize = sizeof(cf);
                cf.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
                cf.crTextColor = COL_SYN_DEFAULT;
                cf.yHeight = 220; // 11pt
                lstrcpynA(cf.szFaceName, "Consolas", LF_FACESIZE);
                SendMessageA(g_editor, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&cf));
            }

            g_termHdr = CreateWindowExA(
                0, "STATIC", "  TERMINAL — NVM v1.0.0 OUTPUT",
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                220, 400, 600, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TERM_HDR)), g_hInst, nullptr);
            SendMessageA(g_termHdr, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);

            g_termEdit = CreateWindowExA(
                0, "EDIT", "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
                    ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_READONLY,
                220, 424, 600, 156, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TERM_EDIT)), g_hInst, nullptr);
            SendMessageA(g_termEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_termFont), TRUE);
            SendMessageA(g_termEdit, EM_SETLIMITTEXT, 0, 0);

            g_statusBar = CreateWindowExA(
                0, "STATIC", "  Naag (.ng)  |  UTF-8  |  Ln: 1, Col: 1  |  NVM v1.0.0 Ready",
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                0, 580, 820, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_STATUS_BAR)), g_hInst, nullptr);
            SendMessageA(g_statusBar, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);

            populateSidebar();
            appendTerminalText("Naag Studio Terminal Ready (NVM v1.0.0). Press F5 or click '> Run (F5)' to execute.\n");
            return 0;
        }
        case WM_SIZE:
            layoutWindow(LOWORD(lParam), HIWORD(lParam));
            return 0;
        case WM_SETFOCUS:
            if (g_editor) SetFocus(g_editor);
            return 0;
        case WM_DRAWITEM: {
            DRAWITEMSTRUCT* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (dis && (dis->CtlID == IDC_BTN_RUN || dis->CtlID == IDC_BTN_COMPILE)) {
                COLORREF bg = (dis->CtlID == IDC_BTN_RUN) ? COL_BG_BTN_RUN : COL_BG_BTN_CMP;
                if (dis->itemState & ODS_SELECTED) {
                    bg = (dis->CtlID == IDC_BTN_RUN) ? RGB(0x10, 0x65, 0x48) : RGB(0x2c, 0x2f, 0x33);
                }
                HBRUSH br = CreateSolidBrush(bg);
                FillRect(dis->hDC, &dis->rcItem, br);
                DeleteObject(br);

                SetBkMode(dis->hDC, TRANSPARENT);
                SetTextColor(dis->hDC, COL_FG_WHITE);
                char txt[64] = "";
                GetWindowTextA(dis->hwndItem, txt, sizeof(txt));
                DrawTextA(dis->hDC, txt, -1, &dis->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                return TRUE;
            }
            break;
        }
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, COL_FG_TEXT);
            SetBkColor(hdc, COL_BG_SIDEBAR);
            return reinterpret_cast<INT_PTR>(g_brSidebar);
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            HWND ctrl = reinterpret_cast<HWND>(lParam);
            if (ctrl == g_statusBar) {
                SetTextColor(hdc, COL_FG_WHITE);
                SetBkColor(hdc, COL_BG_STATUS);
                return reinterpret_cast<INT_PTR>(g_brStatus);
            }
            if (ctrl == g_termEdit || ctrl == g_termHdr) {
                SetTextColor(hdc, (ctrl == g_termHdr) ? COL_FG_MUTED : COL_FG_TEXT);
                SetBkColor(hdc, COL_BG_TERMINAL);
                return reinterpret_cast<INT_PTR>(g_brTerminal);
            }
            if (ctrl == g_sidebarHdr || ctrl == g_toolbarFile) {
                SetTextColor(hdc, (ctrl == g_sidebarHdr) ? COL_FG_MUTED : COL_FG_WHITE);
                SetBkColor(hdc, COL_BG_SIDEBAR);
                return reinterpret_cast<INT_PTR>(g_brSidebar);
            }
            break;
        }
        case WM_NOTIFY: {
            NMHDR* nm = reinterpret_cast<NMHDR*>(lParam);
            if (nm && nm->hwndFrom == g_editor && nm->code == EN_SELCHANGE) {
                updateStatusAndTitle();
            }
            return 0;
        }
        case WM_APP_TERM_APPEND: {
            std::string* chunk = reinterpret_cast<std::string*>(lParam);
            if (chunk) {
                appendTerminalText(*chunk);
                delete chunk;
            }
            return 0;
        }
        case WM_APP_PROC_DONE: {
            g_procRunning = false;
            std::ostringstream ss;
            ss << "[Process exited with code " << static_cast<unsigned long>(wParam) << "]\n";
            appendTerminalText(ss.str());
            g_vmStatus = "NVM v1.0.0 Ready";
            updateStatusAndTitle();
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);

            if (id == IDC_EDITOR_RICH && code == EN_CHANGE && !g_isHighlighting) {
                g_isModified = true;
                applySyntaxHighlighting();
                updateStatusAndTitle();
                return 0;
            }
            if (id == IDC_SIDEBAR_LIST && (code == LBN_SELCHANGE || code == LBN_DBLCLK)) {
                LRESULT idx = SendMessageA(g_sidebarList, LB_GETCURSEL, 0, 0);
                if (idx != LB_ERR && static_cast<size_t>(idx) < g_sidebarEntries.size()) {
                    loadFileIntoEditor(g_sidebarEntries[static_cast<size_t>(idx)].fullPath);
                }
                return 0;
            }
            switch (id) {
                case IDM_FILE_NEW:
                    newFile();
                    return 0;
                case IDM_FILE_OPEN:
                    openFileDialog();
                    return 0;
                case IDM_FILE_SAVE:
                    saveCurrentFile(false);
                    return 0;
                case IDM_FILE_SAVEAS:
                    saveCurrentFile(true);
                    return 0;
                case IDM_FILE_EXIT:
                    PostMessageA(hwnd, WM_CLOSE, 0, 0);
                    return 0;
                case IDM_EDIT_UNDO:
                    SendMessageA(g_editor, EM_UNDO, 0, 0);
                    return 0;
                case IDM_EDIT_CUT:
                    SendMessageA(g_editor, WM_CUT, 0, 0);
                    return 0;
                case IDM_EDIT_COPY:
                    SendMessageA(g_editor, WM_COPY, 0, 0);
                    return 0;
                case IDM_EDIT_PASTE:
                    SendMessageA(g_editor, WM_PASTE, 0, 0);
                    return 0;
                case IDM_EDIT_SELALL:
                    SendMessageA(g_editor, EM_SETSEL, 0, -1);
                    return 0;
                case IDC_BTN_RUN:
                case IDM_RUN_CODE:
                    runNvmInTerminal(false);
                    return 0;
                case IDC_BTN_COMPILE:
                case IDM_RUN_COMPILE:
                    runNvmInTerminal(true);
                    return 0;
                case IDM_RUN_CLEAR:
                    SetWindowTextA(g_termEdit, "");
                    return 0;
                case IDM_HELP_DOCS:
                    openDocumentation();
                    return 0;
                case IDM_HELP_EX_MARIO:
                    loadBuiltInExample("06_mario_game.ng");
                    return 0;
                case IDM_HELP_EX_WEB:
                    loadBuiltInExample("04_csv_and_web.ng");
                    return 0;
                case IDM_HELP_ABOUT:
                    MessageBoxA(
                        hwnd,
                        "Naag Studio — Official Naag IDE (NVM v1.0.0)\n\n"
                        "Dark-mode Win32 IDE with real-time Naag syntax highlighting,\n"
                        "Explorer sidebar, and integrated NVM terminal.\n\n"
                        "Created by Anuj Rawal | A.R. Labs",
                        "About Naag Studio",
                        MB_OK | MB_ICONINFORMATION);
                    return 0;
            }
            break;
        }
        case WM_CLOSE: {
            if (g_isModified) {
                std::string name = g_currentFile.empty() ? "untitled.ng" : getFileName(g_currentFile);
                int ans = MessageBoxA(
                    hwnd, ("Save changes to " + name + "?").c_str(),
                    "Naag Studio", MB_YESNOCANCEL | MB_ICONQUESTION);
                if (ans == IDCANCEL) return 0;
                if (ans == IDYES && !saveCurrentFile(false)) return 0;
            }
            DestroyWindow(hwnd);
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

std::string stripQuotes(const std::string& s) {
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

} // namespace

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR lpCmdLine, int nCmdShow) {
    g_hInst = hInstance;
    g_hRichEdit = LoadLibraryA("Msftedit.dll");

    char modPath[MAX_PATH] = "";
    GetModuleFileNameA(nullptr, modPath, MAX_PATH);
    g_exeDir = getDirName(modPath);
    g_nvmPath = g_exeDir + "\\nvm.exe";

    g_codeFont = CreateFontA(
        -15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
    g_termFont = CreateFontA(
        -14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
    g_uiFont = CreateFontA(
        -13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    g_uiBoldFont = CreateFontA(
        -13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");

    g_brSidebar  = CreateSolidBrush(COL_BG_SIDEBAR);
    g_brTerminal = CreateSolidBrush(COL_BG_TERMINAL);
    g_brStatus   = CreateSolidBrush(COL_BG_STATUS);
    g_brEditorBg = CreateSolidBrush(COL_BG_EDITOR);

    HICON hAppIcon = LoadIconA(hInstance, MAKEINTRESOURCEA(IDI_APP_ICON));
    if (!hAppIcon) hAppIcon = LoadIconA(nullptr, IDI_APPLICATION);

    WNDCLASSA wc{};
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = "NaagStudioMainClass";
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.hIcon = hAppIcon;
    wc.hbrBackground = g_brEditorBg;
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(
        0, "NaagStudioMainClass", "Naag Studio — Official Naag IDE (NVM v1.0.0)",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1140, 740,
        nullptr, createStudioMenu(), hInstance, nullptr);

    if (!hwnd) return 1;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    if (lpCmdLine && lpCmdLine[0] != '\0') {
        std::string arg = stripQuotes(lpCmdLine);
        if (!arg.empty() && fileExists(arg)) {
            loadFileIntoEditor(arg);
        } else {
            newFile();
        }
    } else {
        std::string defaultEx = g_exeDir + "\\..\\examples\\01_basics.ng";
        if (fileExists(defaultEx)) {
            loadFileIntoEditor(defaultEx);
        } else {
            newFile();
        }
    }

    ACCEL accels[] = {
        {FCONTROL | FVIRTKEY, 'N', IDM_FILE_NEW},
        {FCONTROL | FVIRTKEY, 'O', IDM_FILE_OPEN},
        {FCONTROL | FVIRTKEY, 'S', IDM_FILE_SAVE},
        {FCONTROL | FVIRTKEY, 'B', IDM_RUN_COMPILE},
        {FCONTROL | FVIRTKEY, 'A', IDM_EDIT_SELALL},
        {FVIRTKEY, VK_F5, IDM_RUN_CODE}
    };
    HACCEL hAccel = CreateAcceleratorTableA(accels, sizeof(accels) / sizeof(accels[0]));

    MSG msg;
    while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
        if (!hAccel || !TranslateAcceleratorA(hwnd, hAccel, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }

    if (hAccel) DestroyAcceleratorTable(hAccel);
    if (g_brSidebar) DeleteObject(g_brSidebar);
    if (g_brTerminal) DeleteObject(g_brTerminal);
    if (g_brStatus) DeleteObject(g_brStatus);
    if (g_brEditorBg) DeleteObject(g_brEditorBg);
    if (g_codeFont) DeleteObject(g_codeFont);
    if (g_termFont) DeleteObject(g_termFont);
    if (g_uiFont) DeleteObject(g_uiFont);
    if (g_uiBoldFont) DeleteObject(g_uiBoldFont);
    if (g_hRichEdit) FreeLibrary(g_hRichEdit);
    return static_cast<int>(msg.wParam);
}
