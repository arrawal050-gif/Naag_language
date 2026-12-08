#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <richedit.h>
#include <shellapi.h>

#include "naag_keywords.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <set>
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
constexpr int IDM_FILE_CLOSE_TAB    = 1006;
constexpr int IDM_FILE_EXIT         = 1005;

constexpr int IDM_EDIT_UNDO         = 2001;
constexpr int IDM_EDIT_CUT          = 2002;
constexpr int IDM_EDIT_COPY         = 2003;
constexpr int IDM_EDIT_PASTE        = 2004;
constexpr int IDM_EDIT_SELALL       = 2005;
constexpr int IDM_EDIT_FIND         = 2006;
constexpr int IDM_EDIT_GOTO         = 2007;
constexpr int IDM_EDIT_AUTOCOMPLETE = 2008;

constexpr int IDM_RUN_CODE          = 3001;
constexpr int IDM_RUN_COMPILE       = 3002;
constexpr int IDM_RUN_CHECK         = 3004;
constexpr int IDM_RUN_STOP          = 3005;
constexpr int IDM_RUN_CLEAR         = 3003;

constexpr int IDM_DBG_TOGGLE_BP     = 3101;
constexpr int IDM_DBG_START_CONT    = 3102;
constexpr int IDM_DBG_STEP_OVER     = 3103;
constexpr int IDM_DBG_STEP_INTO     = 3104;
constexpr int IDM_DBG_STOP          = 3105;

constexpr int IDM_HELP_DOCS         = 4001;
constexpr int IDM_HELP_EX_MARIO     = 4002;
constexpr int IDM_HELP_EX_WEB       = 4003;
constexpr int IDM_HELP_ABOUT        = 4004;
constexpr int IDM_HELP_LANG_TOGGLE  = 4005;

constexpr int IDC_SIDEBAR_HDR       = 5001;
constexpr int IDC_SIDEBAR_LIST      = 5002;
constexpr int IDC_TAB_BAR           = 5003;
constexpr int IDC_BTN_RUN           = 5004;
constexpr int IDC_BTN_COMPILE       = 5005;
constexpr int IDC_BTN_CHECK         = 5010;
constexpr int IDC_BTN_STOP          = 5011;
constexpr int IDC_GUTTER            = 5012;
constexpr int IDC_EDITOR_RICH       = 5006;
constexpr int IDC_TERM_HDR          = 5007;
constexpr int IDC_TERM_EDIT         = 5008;
constexpr int IDC_STATUS_BAR        = 5009;
constexpr int IDC_AC_LIST           = 5013;

constexpr UINT WM_APP_TERM_APPEND   = WM_APP + 1;
constexpr UINT WM_APP_PROC_DONE     = WM_APP + 2;
constexpr UINT WM_APP_DIAG_STATUS   = WM_APP + 3;

// VS Code Dark Theme Colors
constexpr COLORREF COL_BG_EDITOR    = RGB(0x1e, 0x1e, 0x1e);
constexpr COLORREF COL_BG_GUTTER    = RGB(0x1e, 0x1e, 0x1e);
constexpr COLORREF COL_BG_SIDEBAR   = RGB(0x25, 0x25, 0x26);
constexpr COLORREF COL_BG_TABBAR    = RGB(0x2d, 0x2d, 0x2d);
constexpr COLORREF COL_BG_TERMINAL  = RGB(0x18, 0x18, 0x18);
constexpr COLORREF COL_BG_STATUS    = RGB(0x00, 0x7a, 0xcc);
constexpr COLORREF COL_BG_BTN_RUN   = RGB(0x16, 0x82, 0x5d);
constexpr COLORREF COL_BG_BTN_CMP   = RGB(0x3a, 0x3d, 0x41);
constexpr COLORREF COL_BG_BTN_STOP  = RGB(0xa1, 0x26, 0x0d);
constexpr COLORREF COL_FG_TEXT      = RGB(0xd4, 0xd4, 0xd4);
constexpr COLORREF COL_FG_MUTED     = RGB(0x9c, 0xdc, 0xfe);
constexpr COLORREF COL_FG_GUTTER    = RGB(0x85, 0x85, 0x85);
constexpr COLORREF COL_FG_WHITE     = RGB(0xff, 0xff, 0xff);
constexpr COLORREF COL_BP_RED       = RGB(0xe5, 0x14, 0x00);

// Syntax Highlighting Colors
constexpr COLORREF COL_SYN_DEFAULT  = RGB(0xd4, 0xd4, 0xd4);
constexpr COLORREF COL_SYN_KEYWORD  = RGB(0x56, 0x9c, 0xd6);
constexpr COLORREF COL_SYN_BUILTIN  = RGB(0xdc, 0xdc, 0xaa);
constexpr COLORREF COL_SYN_CONST    = RGB(0x4e, 0xc9, 0xb0);
constexpr COLORREF COL_SYN_MODULE   = RGB(0xc5, 0x86, 0xc0);
constexpr COLORREF COL_SYN_STRING   = RGB(0xce, 0x91, 0x78);
constexpr COLORREF COL_SYN_COMMENT  = RGB(0x6a, 0x99, 0x55);
constexpr COLORREF COL_SYN_NUMBER   = RGB(0xb5, 0xce, 0xa8);

HINSTANCE g_hInst = nullptr;
HMODULE g_hRichEdit = nullptr;
HWND g_mainWnd = nullptr;
HWND g_sidebarHdr = nullptr;
HWND g_sidebarList = nullptr;
HWND g_tabBar = nullptr;
HWND g_btnRun = nullptr;
HWND g_btnCheck = nullptr;
HWND g_btnCompile = nullptr;
HWND g_btnStop = nullptr;
HWND g_gutter = nullptr;
HWND g_editor = nullptr;
HWND g_termHdr = nullptr;
HWND g_termEdit = nullptr;
HWND g_statusBar = nullptr;
HWND g_acList = nullptr;

WNDPROC g_origEditorProc = nullptr;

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
std::mutex g_procMutex;
HANDLE g_activeProcHandle = nullptr;
std::string g_vmStatus = "NVM v1.0.0 Ready";
std::string g_diagSummary;

// Multi-tab state
struct EditorTab {
    std::string filePath;
    std::string content;
    bool modified = false;
    CHARRANGE sel{0, 0};
    std::set<int> breakpoints;
};
std::vector<EditorTab> g_tabs;
int g_activeTab = -1;

// DAP session state
std::atomic<bool> g_dapRunning{false};
std::mutex g_dapMutex;
HANDLE g_dapWritePipe = nullptr;
HANDLE g_dapProcHandle = nullptr;
int g_dapSeq = 1;

// Autocomplete state
std::vector<std::string> g_acItems;
int g_acPrefixStart = 0;

struct SidebarEntry {
    std::string label;
    std::string fullPath;
};
std::vector<SidebarEntry> g_sidebarEntries;

std::unordered_set<std::string> makeSet(const std::vector<std::string>& v) {
    return std::unordered_set<std::string>(v.begin(), v.end());
}

const std::unordered_set<std::string>& controlSet() {
    static const auto s = makeSet(naag::meta::controlKeywords());
    return s;
}
const std::unordered_set<std::string>& builtinSet() {
    static const auto s = makeSet(naag::meta::builtinFunctions());
    return s;
}
const std::unordered_set<std::string>& constLogicSet() {
    static const auto s = makeSet(naag::meta::constLogicKeywords());
    return s;
}
const std::unordered_set<std::string>& moduleSet() {
    static const auto s = makeSet(naag::meta::stdlibModules());
    return s;
}
const std::unordered_set<std::string>& stdlibFnSet() {
    static const auto s = makeSet(naag::meta::stdlibFunctions());
    return s;
}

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

std::string normalizeLf(const std::string& raw) {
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
    return normalized;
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
    setRichColor(0, totalLen, COL_SYN_DEFAULT);

    size_t i = 0;
    while (i < text.size()) {
        char c = text[i];

        if (c == '/' && i + 1 < text.size() && text[i + 1] == '/') {
            size_t start = i;
            while (i < text.size() && text[i] != '\r' && text[i] != '\n') ++i;
            setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_COMMENT);
            continue;
        }
        if (c == '"') {
            size_t start = i++;
            while (i < text.size()) {
                if (text[i] == '\\' && i + 1 < text.size()) { i += 2; continue; }
                if (text[i] == '"') { ++i; break; }
                if (text[i] == '\r' || text[i] == '\n') break;
                ++i;
            }
            setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_STRING);
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(c))) {
            size_t start = i;
            while (i < text.size() && (std::isdigit(static_cast<unsigned char>(text[i])) || text[i] == '.')) ++i;
            setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_NUMBER);
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            size_t start = i;
            while (i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_')) ++i;
            std::string word = text.substr(start, i - start);
            if (controlSet().count(word)) {
                setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_KEYWORD);
            } else if (builtinSet().count(word) || stdlibFnSet().count(word)) {
                setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_BUILTIN);
            } else if (constLogicSet().count(word)) {
                setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_CONST);
            } else if (moduleSet().count(word)) {
                setRichColor(static_cast<LONG>(start), static_cast<LONG>(i), COL_SYN_MODULE);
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
    if (g_gutter) InvalidateRect(g_gutter, nullptr, FALSE);

    g_isHighlighting = false;
}

std::string bracketMatchHint(const std::string& text, LONG pos) {
    if (pos < 0 || static_cast<size_t>(pos) > text.size()) return "";
    size_t idx = static_cast<size_t>(pos);
    if (idx > 0 && (text[idx - 1] == '{' || text[idx - 1] == '}' ||
                    text[idx - 1] == '(' || text[idx - 1] == ')' ||
                    text[idx - 1] == '[' || text[idx - 1] == ']')) {
        char ch = text[idx - 1];
        bool forward = (ch == '{' || ch == '(' || ch == '[');
        char openCh = forward ? ch : (ch == '}' ? '{' : (ch == ')' ? '(' : '['));
        char closeCh = forward ? (ch == '{' ? '}' : (ch == '(' ? ')' : ']')) : ch;
        int depth = 0;
        if (forward) {
            for (size_t k = idx - 1; k < text.size(); ++k) {
                if (text[k] == openCh) ++depth;
                else if (text[k] == closeCh && --depth == 0) return "  |  Match: ()";
            }
        } else {
            for (size_t k = idx; k > 0; --k) {
                if (text[k - 1] == closeCh) ++depth;
                else if (text[k - 1] == openCh && --depth == 0) return "  |  Match: ()";
            }
        }
        return "  |  Unmatched '" + std::string(1, ch) + "'";
    }
    return "";
}

void syncActiveTabFromEditor() {
    if (g_activeTab >= 0 && static_cast<size_t>(g_activeTab) < g_tabs.size()) {
        g_tabs[static_cast<size_t>(g_activeTab)].filePath = g_currentFile;
        g_tabs[static_cast<size_t>(g_activeTab)].content = getRichEditTextExact();
        g_tabs[static_cast<size_t>(g_activeTab)].modified = g_isModified;
        SendMessageA(g_editor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&g_tabs[static_cast<size_t>(g_activeTab)].sel));
    }
}

void updateStatusAndTitle() {
    std::string name = g_currentFile.empty() ? "untitled.ng" : getFileName(g_currentFile);
    std::string modMark = g_isModified ? "*" : "";
    std::string title = modMark + name + " - Naag Studio 2.0 (NVM v1.0.0)";
    SetWindowTextA(g_mainWnd, title.c_str());

    if (g_activeTab >= 0 && static_cast<size_t>(g_activeTab) < g_tabs.size()) {
        g_tabs[static_cast<size_t>(g_activeTab)].filePath = g_currentFile;
        g_tabs[static_cast<size_t>(g_activeTab)].modified = g_isModified;
    }
    if (g_tabBar) InvalidateRect(g_tabBar, nullptr, FALSE);
    if (g_gutter) InvalidateRect(g_gutter, nullptr, FALSE);

    if (g_editor && g_statusBar) {
        CHARRANGE cr{};
        SendMessageA(g_editor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&cr));
        LRESULT lineIdx = SendMessageA(g_editor, EM_EXLINEFROMCHAR, 0, cr.cpMin);
        LRESULT lineStart = SendMessageA(g_editor, EM_LINEINDEX, lineIdx, 0);
        int ln = static_cast<int>(lineIdx) + 1;
        int col = static_cast<int>(cr.cpMin - static_cast<LONG>(lineStart)) + 1;
        std::string text = getRichEditTextExact();

        std::ostringstream ss;
        ss << "  Naag (.ng)  |  Ln: " << ln << ", Col: " << col
           << bracketMatchHint(text, cr.cpMin)
           << "  |  " << g_vmStatus;
        if (!g_diagSummary.empty()) {
            ss << "  |  " << g_diagSummary;
        }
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
            if (!dup) g_sidebarEntries.push_back({prefix + fd.cFileName, full});
        }
    } while (FindNextFileA(hFind, &fd));
    FindClose(hFind);
}

void populateSidebar() {
    if (!g_sidebarList) return;
    SendMessageA(g_sidebarList, LB_RESETCONTENT, 0, 0);
    g_sidebarEntries.clear();

    if (!g_currentFile.empty()) {
        std::string curDir = getDirName(g_currentFile);
        addNgFilesFromDir(curDir, "[proj] ");
        addNgFilesFromDir(curDir + "\\src", "src\\");
        addNgFilesFromDir(curDir + "\\tests", "tests\\");
    }
    std::string exDirs[] = { g_exeDir + "\\..\\examples", g_exeDir + "\\examples" };
    for (const auto& d : exDirs) {
        if (dirExists(d)) {
            addNgFilesFromDir(d, "ex\\");
            break;
        }
    }
    for (const auto& e : g_sidebarEntries) {
        SendMessageA(g_sidebarList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(e.label.c_str()));
    }
}

bool saveCurrentFile(bool forceDialog);
void runDiagnosticsCheck();

void switchToTab(int idx) {
    if (idx < 0 || static_cast<size_t>(idx) >= g_tabs.size() || idx == g_activeTab) return;
    syncActiveTabFromEditor();
    g_activeTab = idx;
    const EditorTab& tab = g_tabs[static_cast<size_t>(idx)];
    g_isHighlighting = true;
    SetWindowTextA(g_editor, tab.content.c_str());
    g_isHighlighting = false;
    g_currentFile = tab.filePath;
    g_isModified = tab.modified;
    SendMessageA(g_editor, EM_SETMODIFY, tab.modified ? TRUE : FALSE, 0);
    applySyntaxHighlighting();
    SendMessageA(g_editor, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&tab.sel));
    populateSidebar();
    updateStatusAndTitle();
    SetFocus(g_editor);
}

bool loadFileIntoEditor(const std::string& path) {
    for (size_t i = 0; i < g_tabs.size(); ++i) {
        if (g_tabs[i].filePath == path) {
            switchToTab(static_cast<int>(i));
            return true;
        }
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        MessageBoxA(g_mainWnd, ("Unable to open file:\n" + path).c_str(), "Open Error", MB_OK | MB_ICONERROR);
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string content = ss.str();

    syncActiveTabFromEditor();
    EditorTab tab;
    tab.filePath = path;
    tab.content = content;
    tab.modified = false;
    g_tabs.push_back(std::move(tab));
    g_activeTab = static_cast<int>(g_tabs.size()) - 1;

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
    std::string normalized = normalizeLf(getRichEditTextExact());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        MessageBoxA(g_mainWnd, ("Failed to save file:\n" + path).c_str(), "Save Error", MB_OK | MB_ICONERROR);
        return false;
    }
    out.write(normalized.data(), static_cast<std::streamsize>(normalized.size()));
    g_currentFile = path;
    g_isModified = false;
    SendMessageA(g_editor, EM_SETMODIFY, FALSE, 0);
    syncActiveTabFromEditor();
    populateSidebar();
    updateStatusAndTitle();
    return true;
}

bool saveCurrentFile(bool forceDialog) {
    if (!forceDialog && !g_currentFile.empty()) {
        bool ok = writeEditorToPath(g_currentFile);
        if (ok) runDiagnosticsCheck();
        return ok;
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
        bool ok = writeEditorToPath(fileBuf);
        if (ok) runDiagnosticsCheck();
        return ok;
    }
    return false;
}

void newFile() {
    syncActiveTabFromEditor();
    const char* starter =
        "// Naag Studio 2.0 — Quick Starter\n"
        "shuru {\n"
        "    naam = \"A.R. Labs\"\n"
        "    dikha(\"Namaste from \" + naam + \"!\")\n"
        "} khatam\n";

    EditorTab tab;
    tab.content = starter;
    g_tabs.push_back(std::move(tab));
    g_activeTab = static_cast<int>(g_tabs.size()) - 1;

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

void closeCurrentTab() {
    if (g_tabs.empty() || g_activeTab < 0) return;
    if (g_isModified) {
        std::string name = g_currentFile.empty() ? "untitled.ng" : getFileName(g_currentFile);
        int ans = MessageBoxA(g_mainWnd, ("Save changes to " + name + "?").c_str(),
                              "Naag Studio", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (ans == IDCANCEL) return;
        if (ans == IDYES && !saveCurrentFile(false)) return;
    }
    g_tabs.erase(g_tabs.begin() + g_activeTab);
    if (g_tabs.empty()) {
        g_activeTab = -1;
        newFile();
    } else {
        int next = (g_activeTab >= static_cast<int>(g_tabs.size())) ? static_cast<int>(g_tabs.size()) - 1 : g_activeTab;
        g_activeTab = -1;
        switchToTab(next);
    }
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

// --- Compile-only Diagnostics (B3) via `nvm check` ---
void runDiagnosticsCheck() {
    if (!fileExists(g_nvmPath)) return;
    std::string target = g_currentFile;
    std::string tempPath;
    if (target.empty() || g_isModified) {
        char tmpDir[MAX_PATH] = "";
        GetTempPathA(MAX_PATH, tmpDir);
        tempPath = std::string(tmpDir) + "naag_studio_diag.ng";
        std::string body = normalizeLf(getRichEditTextExact());
        std::ofstream out(tempPath, std::ios::binary | std::ios::trunc);
        if (!out) return;
        out.write(body.data(), static_cast<std::streamsize>(body.size()));
        target = tempPath;
    }
    std::string workDir = g_currentFile.empty() ? getDirName(target) : getDirName(g_currentFile);

    std::thread([target, tempPath, workDir]() {
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE rd = nullptr, wr = nullptr;
        if (!CreatePipe(&rd, &wr, &sa, 0)) return;
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOA si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = wr;
        si.hStdError = wr;
        PROCESS_INFORMATION pi{};
        std::string cmd = "\"" + g_nvmPath + "\" check \"" + target + "\"";
        std::vector<char> cmdBuf(cmd.begin(), cmd.end());
        cmdBuf.push_back('\0');
        BOOL ok = CreateProcessA(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
                                 CREATE_NO_WINDOW, nullptr, workDir.c_str(), &si, &pi);
        CloseHandle(wr);
        std::string output;
        if (ok) {
            char buf[1024];
            DWORD n = 0;
            while (ReadFile(rd, buf, sizeof(buf) - 1, &n, nullptr) && n > 0) {
                output.append(buf, n);
            }
            WaitForSingleObject(pi.hProcess, INFINITE);
            DWORD ec = 0;
            GetExitCodeProcess(pi.hProcess, &ec);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            if (ec != 0) {
                std::string* msg = new std::string("[Diagnostics]\n" + output);
                PostMessageA(g_mainWnd, WM_APP_TERM_APPEND, 0, reinterpret_cast<LPARAM>(msg));
                std::string* st = new std::string("Diagnostics: Error");
                PostMessageA(g_mainWnd, WM_APP_DIAG_STATUS, 0, reinterpret_cast<LPARAM>(st));
            } else {
                std::string* st = new std::string("Diagnostics: OK");
                PostMessageA(g_mainWnd, WM_APP_DIAG_STATUS, 0, reinterpret_cast<LPARAM>(st));
            }
        }
        CloseHandle(rd);
        if (!tempPath.empty()) DeleteFileA(tempPath.c_str());
    }).detach();
}

void stopRunningProcess() {
    std::lock_guard<std::mutex> lk(g_procMutex);
    if (g_activeProcHandle) {
        TerminateProcess(g_activeProcHandle, 1);
        appendTerminalText("[Stopped] Execution terminated by user.\n");
    }
}

void runNvmInTerminal(bool compileOnly) {
    if (g_procRunning.load()) {
        appendTerminalText("[Info] A Naag process is already running (press Shift+F5 to stop)...\n");
        return;
    }
    if (!saveCurrentFile(false)) return;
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

    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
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

    BOOL ok = CreateProcessA(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
                             CREATE_NO_WINDOW, nullptr, workDir.c_str(), &si, &pi);
    CloseHandle(stdoutWrite);

    if (!ok) {
        CloseHandle(stdoutRead);
        appendTerminalText("[Error] Could not start nvm.exe\n");
        g_vmStatus = "NVM v1.0.0 Ready";
        updateStatusAndTitle();
        return;
    }

    {
        std::lock_guard<std::mutex> lk(g_procMutex);
        g_activeProcHandle = pi.hProcess;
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
        {
            std::lock_guard<std::mutex> lk(g_procMutex);
            if (g_activeProcHandle == hProc) g_activeProcHandle = nullptr;
        }
        CloseHandle(stdoutRead);
        CloseHandle(hProc);
        CloseHandle(hThread);
        PostMessageA(g_mainWnd, WM_APP_PROC_DONE, static_cast<WPARAM>(exitCode), 0);
    }).detach();
}

// --- DAP Debugger Integration (B5) ---
void sendDapJson(const std::string& jsonBody) {
    std::lock_guard<std::mutex> lk(g_dapMutex);
    if (!g_dapWritePipe) return;
    std::string frame = "Content-Length: " + std::to_string(jsonBody.size()) + "\r\n\r\n" + jsonBody;
    DWORD written = 0;
    WriteFile(g_dapWritePipe, frame.data(), static_cast<DWORD>(frame.size()), &written, nullptr);
}

void stopDapSession() {
    if (!g_dapRunning.load()) return;
    sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"disconnect\"}");
    std::lock_guard<std::mutex> lk(g_dapMutex);
    if (g_dapWritePipe) { CloseHandle(g_dapWritePipe); g_dapWritePipe = nullptr; }
    if (g_dapProcHandle) { TerminateProcess(g_dapProcHandle, 0); g_dapProcHandle = nullptr; }
    g_dapRunning = false;
    g_vmStatus = "NVM v1.0.0 Ready";
}

void toggleBreakpointAtCaret() {
    if (g_activeTab < 0 || static_cast<size_t>(g_activeTab) >= g_tabs.size()) return;
    CHARRANGE cr{};
    SendMessageA(g_editor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&cr));
    int ln = static_cast<int>(SendMessageA(g_editor, EM_EXLINEFROMCHAR, 0, cr.cpMin)) + 1;
    auto& bps = g_tabs[static_cast<size_t>(g_activeTab)].breakpoints;
    if (bps.count(ln)) bps.erase(ln);
    else bps.insert(ln);
    if (g_gutter) InvalidateRect(g_gutter, nullptr, FALSE);
}

void startOrContinueDebug() {
    if (g_dapRunning.load()) {
        sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"continue\"}");
        return;
    }
    if (!saveCurrentFile(false)) return;
    if (!fileExists(g_nvmPath)) return;

    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE inRd = nullptr, inWr = nullptr, outRd = nullptr, outWr = nullptr;
    if (!CreatePipe(&inRd, &inWr, &sa, 0) || !CreatePipe(&outRd, &outWr, &sa, 0)) return;
    SetHandleInformation(inWr, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(outRd, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = inRd;
    si.hStdOutput = outWr;
    si.hStdError = outWr;

    PROCESS_INFORMATION pi{};
    std::string cmd = "\"" + g_nvmPath + "\" --dap";
    std::vector<char> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back('\0');
    BOOL ok = CreateProcessA(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
                             CREATE_NO_WINDOW, nullptr, getDirName(g_currentFile).c_str(), &si, &pi);
    CloseHandle(inRd);
    CloseHandle(outWr);
    if (!ok) { CloseHandle(inWr); CloseHandle(outRd); return; }

    {
        std::lock_guard<std::mutex> lk(g_dapMutex);
        g_dapWritePipe = inWr;
        g_dapProcHandle = pi.hProcess;
        g_dapSeq = 1;
    }
    g_dapRunning = true;
    g_vmStatus = "Debugging (DAP)";
    updateStatusAndTitle();
    appendTerminalText("\n[DAP] Started debugger for " + g_currentFile + "\n");

    std::string progPath = g_currentFile;
    for (char& c : progPath) if (c == '\\') c = '/';
    std::set<int> bps = (g_activeTab >= 0 && static_cast<size_t>(g_activeTab) < g_tabs.size())
                            ? g_tabs[static_cast<size_t>(g_activeTab)].breakpoints
                            : std::set<int>{};

    sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"initialize\"}");
    sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"launch\",\"arguments\":{\"program\":\"" + progPath + "\",\"stopOnEntry\":" + (bps.empty() ? "true" : "false") + "}}");
    std::ostringstream bpArr;
    bool first = true;
    for (int ln : bps) {
        if (!first) bpArr << ",";
        bpArr << "{\"line\":" << ln << "}";
        first = false;
    }
    sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"setBreakpoints\",\"arguments\":{\"breakpoints\":[" + bpArr.str() + "]}}");
    sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"configurationDone\"}");

    std::thread([outRd, hProc = pi.hProcess, hThread = pi.hThread]() {
        char buf[4096];
        DWORD n = 0;
        while (ReadFile(outRd, buf, sizeof(buf) - 1, &n, nullptr) && n > 0) {
            std::string chunk(buf, n);
            std::string* msg = new std::string("[DAP] " + chunk + "\n");
            PostMessageA(g_mainWnd, WM_APP_TERM_APPEND, 0, reinterpret_cast<LPARAM>(msg));
            if (chunk.find("\"event\":\"stopped\"") != std::string::npos) {
                sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"stackTrace\"}");
                sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"variables\",\"arguments\":{\"variablesReference\":1}}");
            }
        }
        WaitForSingleObject(hProc, INFINITE);
        CloseHandle(outRd);
        CloseHandle(hProc);
        CloseHandle(hThread);
        {
            std::lock_guard<std::mutex> lk(g_dapMutex);
            if (g_dapWritePipe) { CloseHandle(g_dapWritePipe); g_dapWritePipe = nullptr; }
            g_dapProcHandle = nullptr;
        }
        g_dapRunning = false;
        std::string* doneMsg = new std::string("[DAP] Debug session ended.\n");
        PostMessageA(g_mainWnd, WM_APP_TERM_APPEND, 0, reinterpret_cast<LPARAM>(doneMsg));
        std::string* st = new std::string("NVM v1.0.0 Ready");
        PostMessageA(g_mainWnd, WM_APP_DIAG_STATUS, 1, reinterpret_cast<LPARAM>(st));
    }).detach();
}

// --- Autocomplete (B2) ---
void hideAutocomplete() {
    if (g_acList) ShowWindow(g_acList, SW_HIDE);
}

void collectSymbols(const std::string& text, const std::string& prefix, std::vector<std::string>& out) {
    std::set<std::string> uniq;
    auto addIfMatch = [&](const std::string& s) {
        if (prefix.empty() || s.rfind(prefix, 0) == 0) uniq.insert(s);
    };
    for (const auto& k : naag::meta::controlKeywords()) addIfMatch(k);
    for (const auto& k : naag::meta::builtinFunctions()) addIfMatch(k);
    for (const auto& k : naag::meta::constLogicKeywords()) addIfMatch(k);
    for (const auto& k : naag::meta::stdlibModules()) addIfMatch(k);
    for (const auto& k : naag::meta::stdlibFunctions()) addIfMatch(k);

    // Scan current buffer for `kaam fn(...)` and `var =`
    std::istringstream iss(text);
    std::string tok;
    std::string prev;
    while (iss >> tok) {
        if (prev == "kaam") {
            size_t p = tok.find('(');
            std::string fn = (p == std::string::npos) ? tok : tok.substr(0, p);
            if (!fn.empty()) addIfMatch(fn);
        }
        if (tok == "=" && !prev.empty() && (std::isalpha(static_cast<unsigned char>(prev[0])) || prev[0] == '_')) {
            addIfMatch(prev);
        }
        prev = tok;
    }
    out.assign(uniq.begin(), uniq.end());
}

void triggerAutocomplete(bool force) {
    if (!g_editor || !g_acList) return;
    CHARRANGE cr{};
    SendMessageA(g_editor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&cr));
    std::string text = getRichEditTextExact();
    LONG pos = cr.cpMin;
    if (pos < 0 || static_cast<size_t>(pos) > text.size()) { hideAutocomplete(); return; }

    LONG start = pos;
    while (start > 0 && (std::isalnum(static_cast<unsigned char>(text[static_cast<size_t>(start - 1)])) ||
                         text[static_cast<size_t>(start - 1)] == '_')) {
        --start;
    }
    std::string prefix = text.substr(static_cast<size_t>(start), static_cast<size_t>(pos - start));
    if (!force && prefix.size() < 2) { hideAutocomplete(); return; }

    g_acPrefixStart = static_cast<int>(start);
    collectSymbols(text, prefix, g_acItems);
    if (g_acItems.empty()) { hideAutocomplete(); return; }

    SendMessageA(g_acList, LB_RESETCONTENT, 0, 0);
    for (const auto& item : g_acItems) {
        SendMessageA(g_acList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
    }
    SendMessageA(g_acList, LB_SETCURSEL, 0, 0);

    POINT pt{};
    SendMessageA(g_editor, EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&pt), static_cast<LPARAM>(pos));
    RECT edRect{};
    GetWindowRect(g_editor, &edRect);
    MapWindowPoints(nullptr, g_mainWnd, reinterpret_cast<LPPOINT>(&edRect), 2);
    int listH = std::min(160, static_cast<int>(g_acItems.size()) * 18 + 6);
    MoveWindow(g_acList, edRect.left + pt.x, edRect.top + pt.y + 18, 220, listH, TRUE);
    ShowWindow(g_acList, SW_SHOWNA);
    SetWindowPos(g_acList, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void acceptAutocomplete() {
    if (!g_acList || !IsWindowVisible(g_acList)) return;
    LRESULT idx = SendMessageA(g_acList, LB_GETCURSEL, 0, 0);
    if (idx == LB_ERR || static_cast<size_t>(idx) >= g_acItems.size()) { hideAutocomplete(); return; }
    CHARRANGE cur{};
    SendMessageA(g_editor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&cur));
    CHARRANGE rep{static_cast<LONG>(g_acPrefixStart), cur.cpMax};
    SendMessageA(g_editor, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&rep));
    SendMessageA(g_editor, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(g_acItems[static_cast<size_t>(idx)].c_str()));
    hideAutocomplete();
}

// --- Go To Line & Find/Replace Dialogs (B1) ---
std::string showSimpleInputBox(const char* title, const char* prompt, const char* defVal) {
    struct DlgState { std::string result; bool done = false; HWND edit = nullptr; };
    DlgState st;
    HWND dlg = CreateWindowExA(WS_EX_DLGMODALFRAME, "STATIC", title,
                               WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                               300, 240, 320, 140, g_mainWnd, nullptr, g_hInst, nullptr);
    if (!dlg) return "";
    CreateWindowExA(0, "STATIC", prompt, WS_CHILD | WS_VISIBLE, 14, 12, 280, 20, dlg, nullptr, g_hInst, nullptr);
    st.edit = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", defVal, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                              14, 36, 280, 24, dlg, reinterpret_cast<HMENU>(101), g_hInst, nullptr);
    HWND okBtn = CreateWindowExA(0, "BUTTON", "OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                 130, 72, 76, 26, dlg, reinterpret_cast<HMENU>(IDOK), g_hInst, nullptr);
    HWND cancelBtn = CreateWindowExA(0, "BUTTON", "Cancel", WS_CHILD | WS_VISIBLE,
                                     218, 72, 76, 26, dlg, reinterpret_cast<HMENU>(IDCANCEL), g_hInst, nullptr);
    SetFocus(st.edit);
    SendMessageA(st.edit, EM_SETSEL, 0, -1);

    MSG m;
    while (!st.done && IsWindow(dlg) && GetMessageA(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_RETURN) {
            char buf[256] = "";
            GetWindowTextA(st.edit, buf, sizeof(buf));
            st.result = buf;
            st.done = true;
            break;
        }
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) {
            st.done = true;
            break;
        }
        if (m.message == WM_LBUTTONUP && m.hwnd == okBtn) {
            char buf[256] = "";
            GetWindowTextA(st.edit, buf, sizeof(buf));
            st.result = buf;
            st.done = true;
            break;
        }
        if (m.message == WM_LBUTTONUP && m.hwnd == cancelBtn) {
            st.done = true;
            break;
        }
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    if (IsWindow(dlg)) DestroyWindow(dlg);
    return st.result;
}

void goToLineDialog() {
    std::string val = showSimpleInputBox("Go To Line", "Enter line number:", "1");
    if (val.empty()) return;
    int ln = 1;
    try { ln = std::stoi(val); } catch (...) { return; }
    if (ln < 1) ln = 1;
    LRESULT idx = SendMessageA(g_editor, EM_LINEINDEX, static_cast<WPARAM>(ln - 1), 0);
    if (idx < 0) return;
    CHARRANGE cr{static_cast<LONG>(idx), static_cast<LONG>(idx)};
    SendMessageA(g_editor, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&cr));
    SendMessageA(g_editor, EM_SCROLLCARET, 0, 0);
    SetFocus(g_editor);
}

void findAndReplaceDialog() {
    std::string needle = showSimpleInputBox("Find", "Find text:", "");
    if (needle.empty()) return;
    std::string text = getRichEditTextExact();
    CHARRANGE cr{};
    SendMessageA(g_editor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&cr));
    size_t pos = text.find(needle, static_cast<size_t>(cr.cpMax));
    if (pos == std::string::npos) pos = text.find(needle, 0);
    if (pos == std::string::npos) {
        MessageBoxA(g_mainWnd, "Text not found.", "Find", MB_OK | MB_ICONINFORMATION);
        return;
    }
    CHARRANGE found{static_cast<LONG>(pos), static_cast<LONG>(pos + needle.size())};
    SendMessageA(g_editor, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&found));
    SendMessageA(g_editor, EM_SCROLLCARET, 0, 0);
    SetFocus(g_editor);
}

// --- Subclassed RichEdit & Gutter & TabBar ---
LRESULT CALLBACK EditorSubProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_KEYDOWN) {
        if (g_acList && IsWindowVisible(g_acList)) {
            if (wParam == VK_DOWN || wParam == VK_UP) {
                LRESULT cur = SendMessageA(g_acList, LB_GETCURSEL, 0, 0);
                LRESULT cnt = SendMessageA(g_acList, LB_GETCOUNT, 0, 0);
                if (cnt > 0) {
                    LRESULT next = (wParam == VK_DOWN) ? ((cur + 1) % cnt) : ((cur - 1 + cnt) % cnt);
                    SendMessageA(g_acList, LB_SETCURSEL, static_cast<WPARAM>(next), 0);
                }
                return 0;
            }
            if (wParam == VK_TAB || wParam == VK_RETURN) {
                acceptAutocomplete();
                return 0;
            }
            if (wParam == VK_ESCAPE) {
                hideAutocomplete();
                return 0;
            }
        }
    }
    if (msg == WM_CHAR && wParam == '\r') {
        CHARRANGE cr{};
        SendMessageA(hwnd, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&cr));
        LRESULT lineIdx = SendMessageA(hwnd, EM_EXLINEFROMCHAR, 0, cr.cpMin);
        LRESULT lineStart = SendMessageA(hwnd, EM_LINEINDEX, lineIdx, 0);
        std::string text = getRichEditTextExact();
        std::string indent;
        bool openBrace = false;
        if (lineStart >= 0 && static_cast<size_t>(lineStart) <= text.size()) {
            size_t ls = static_cast<size_t>(lineStart);
            size_t le = static_cast<size_t>(cr.cpMin);
            for (size_t k = ls; k < le && (text[k] == ' ' || text[k] == '\t'); ++k) {
                indent.push_back(text[k]);
            }
            for (size_t k = le; k > ls; --k) {
                char c = text[k - 1];
                if (c != ' ' && c != '\t' && c != '\r') {
                    openBrace = (c == '{');
                    break;
                }
            }
        }
        if (openBrace) indent += "    ";
        std::string ins = "\r\n" + indent;
        SendMessageA(hwnd, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(ins.c_str()));
        return 0;
    }
    LRESULT res = CallWindowProcA(g_origEditorProc, hwnd, msg, wParam, lParam);
    if (msg == WM_CHAR) {
        char ch = static_cast<char>(wParam);
        if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_') {
            triggerAutocomplete(false);
        } else {
            hideAutocomplete();
        }
    } else if (msg == WM_VSCROLL || msg == WM_MOUSEWHEEL || msg == WM_KEYUP || msg == WM_LBUTTONUP) {
        if (g_gutter) InvalidateRect(g_gutter, nullptr, FALSE);
    }
    return res;
}

LRESULT CALLBACK GutterProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(COL_BG_GUTTER);
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);

        if (g_editor) {
            SelectObject(hdc, g_codeFont);
            SetBkMode(hdc, TRANSPARENT);
            LRESULT firstVis = SendMessageA(g_editor, EM_GETFIRSTVISIBLELINE, 0, 0);
            LRESULT totalLines = SendMessageA(g_editor, EM_GETLINECOUNT, 0, 0);
            CHARRANGE cr{};
            SendMessageA(g_editor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&cr));
            LRESULT curLine = SendMessageA(g_editor, EM_EXLINEFROMCHAR, 0, cr.cpMin);

            TEXTMETRICA tm{};
            GetTextMetricsA(hdc, &tm);
            int lineH = tm.tmHeight > 0 ? tm.tmHeight : 16;
            const auto* bps = (g_activeTab >= 0 && static_cast<size_t>(g_activeTab) < g_tabs.size())
                                  ? &g_tabs[static_cast<size_t>(g_activeTab)].breakpoints
                                  : nullptr;

            int y = 2;
            for (LRESULT ln = firstVis; ln < totalLines && y < rc.bottom; ++ln, y += lineH) {
                int oneBased = static_cast<int>(ln) + 1;
                if (bps && bps->count(oneBased)) {
                    HBRUSH rbr = CreateSolidBrush(COL_BP_RED);
                    SelectObject(hdc, rbr);
                    Ellipse(hdc, 4, y + 3, 12, y + 11);
                    DeleteObject(rbr);
                }
                SetTextColor(hdc, (ln == curLine) ? COL_FG_WHITE : COL_FG_GUTTER);
                char num[16];
                std::snprintf(num, sizeof(num), "%d", oneBased);
                RECT lr{12, y, rc.right - 6, y + lineH};
                DrawTextA(hdc, num, -1, &lr, DT_RIGHT | DT_SINGLELINE);
            }
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_LBUTTONDOWN && g_editor) {
        int y = HIWORD(lParam);
        HDC hdc = GetDC(hwnd);
        SelectObject(hdc, g_codeFont);
        TEXTMETRICA tm{};
        GetTextMetricsA(hdc, &tm);
        ReleaseDC(hwnd, hdc);
        int lineH = tm.tmHeight > 0 ? tm.tmHeight : 16;
        LRESULT firstVis = SendMessageA(g_editor, EM_GETFIRSTVISIBLELINE, 0, 0);
        int clickedLine = static_cast<int>(firstVis) + (y / lineH) + 1;
        if (g_activeTab >= 0 && static_cast<size_t>(g_activeTab) < g_tabs.size()) {
            auto& bps = g_tabs[static_cast<size_t>(g_activeTab)].breakpoints;
            if (bps.count(clickedLine)) bps.erase(clickedLine);
            else bps.insert(clickedLine);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK TabBarProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(COL_BG_TABBAR);
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);
        SelectObject(hdc, g_uiFont);
        SetBkMode(hdc, TRANSPARENT);
        int x = 0;
        for (size_t i = 0; i < g_tabs.size(); ++i) {
            std::string name = g_tabs[i].filePath.empty() ? "untitled.ng" : getFileName(g_tabs[i].filePath);
            if (g_tabs[i].modified) name = "*" + name;
            int tabW = std::min(170, std::max(95, static_cast<int>(name.size()) * 8 + 26));
            RECT tr{x, 0, x + tabW, rc.bottom};
            HBRUSH tbr = CreateSolidBrush(static_cast<int>(i) == g_activeTab ? COL_BG_EDITOR : COL_BG_TABBAR);
            FillRect(hdc, &tr, tbr);
            DeleteObject(tbr);
            SetTextColor(hdc, static_cast<int>(i) == g_activeTab ? COL_FG_WHITE : COL_FG_GUTTER);
            DrawTextA(hdc, name.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            x += tabW + 1;
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_LBUTTONDOWN) {
        int clickX = LOWORD(lParam);
        int x = 0;
        for (size_t i = 0; i < g_tabs.size(); ++i) {
            std::string name = g_tabs[i].filePath.empty() ? "untitled.ng" : getFileName(g_tabs[i].filePath);
            if (g_tabs[i].modified) name = "*" + name;
            int tabW = std::min(170, std::max(95, static_cast<int>(name.size()) * 8 + 26));
            if (clickX >= x && clickX < x + tabW) {
                switchToTab(static_cast<int>(i));
                break;
            }
            x += tabW + 1;
        }
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

void openDocumentation() {
    std::string candidates[] = {
        g_exeDir + "\\..\\Doc\\docs.html",
        g_exeDir + "\\Doc\\docs.html",
        g_exeDir + "\\..\\README.md"
    };
    for (const auto& p : candidates) {
        if (fileExists(p)) {
            ShellExecuteA(nullptr, "open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
    }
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

HMENU createStudioMenu();
bool g_hinglishUi = true;

HMENU createStudioMenu() {
    HMENU hBar = CreateMenu();

    HMENU hFile = CreatePopupMenu();
    AppendMenuA(hFile, MF_STRING, IDM_FILE_NEW, g_hinglishUi ? "Naya Program\tCtrl+N" : "New File\tCtrl+N");
    AppendMenuA(hFile, MF_STRING, IDM_FILE_OPEN, g_hinglishUi ? "File Kholo (.ng)...\tCtrl+O" : "Open .ng File...\tCtrl+O");
    AppendMenuA(hFile, MF_STRING, IDM_FILE_SAVE, g_hinglishUi ? "Save Karo\tCtrl+S" : "Save\tCtrl+S");
    AppendMenuA(hFile, MF_STRING, IDM_FILE_SAVEAS, g_hinglishUi ? "Naye Naam Se Save Karo..." : "Save As...");
    AppendMenuA(hFile, MF_STRING, IDM_FILE_CLOSE_TAB, g_hinglishUi ? "Tab Band Karo\tCtrl+W" : "Close Tab\tCtrl+W");
    AppendMenuA(hFile, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hFile, MF_STRING, IDM_FILE_EXIT, g_hinglishUi ? "Bahar Niklo\tAlt+F4" : "Exit\tAlt+F4");
    AppendMenuA(hBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hFile), g_hinglishUi ? "&File" : "&File");

    HMENU hEdit = CreatePopupMenu();
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_UNDO, "Undo\tCtrl+Z");
    AppendMenuA(hEdit, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_CUT, "Cut\tCtrl+X");
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_COPY, "Copy\tCtrl+C");
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_PASTE, "Paste\tCtrl+V");
    AppendMenuA(hEdit, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_FIND, g_hinglishUi ? "Dhundo...\tCtrl+F" : "Find...\tCtrl+F");
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_GOTO, g_hinglishUi ? "Line Par Jao...\tCtrl+G" : "Go To Line...\tCtrl+G");
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_AUTOCOMPLETE, g_hinglishUi ? "Sujhaav (Autocomplete)\tCtrl+Space" : "Trigger Autocomplete\tCtrl+Space");
    AppendMenuA(hEdit, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_SELALL, g_hinglishUi ? "Sab Select Karo\tCtrl+A" : "Select All\tCtrl+A");
    AppendMenuA(hBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hEdit), "&Edit");

    HMENU hRun = CreatePopupMenu();
    AppendMenuA(hRun, MF_STRING, IDM_RUN_CODE, g_hinglishUi ? "Program Chalao\tF5" : "Run Code\tF5");
    AppendMenuA(hRun, MF_STRING, IDM_RUN_CHECK, g_hinglishUi ? "Code Samjho (Galtiyan Dekho)\tF7" : "Check Syntax\tF7");
    AppendMenuA(hRun, MF_STRING, IDM_RUN_COMPILE, g_hinglishUi ? "Bytecode Banao (.ngc)\tCtrl+B" : "Compile to .ngc\tCtrl+B");
    AppendMenuA(hRun, MF_STRING, IDM_RUN_STOP, g_hinglishUi ? "Program Roko\tShift+F5" : "Stop Execution\tShift+F5");
    AppendMenuA(hRun, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hRun, MF_STRING, IDM_RUN_CLEAR, g_hinglishUi ? "Output Saaf Karo" : "Clear Terminal");
    AppendMenuA(hBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hRun), g_hinglishUi ? "&Chalao" : "&Run");

    HMENU hDbg = CreatePopupMenu();
    AppendMenuA(hDbg, MF_STRING, IDM_DBG_START_CONT, g_hinglishUi ? "Debug Karo / Aage Badho\tF6" : "Start / Continue Debugging\tF6");
    AppendMenuA(hDbg, MF_STRING, IDM_DBG_TOGGLE_BP, g_hinglishUi ? "Breakpoint Lagao/Hatao\tF9" : "Toggle Breakpoint\tF9");
    AppendMenuA(hDbg, MF_STRING, IDM_DBG_STEP_OVER, "Step Over\tF10");
    AppendMenuA(hDbg, MF_STRING, IDM_DBG_STEP_INTO, "Step Into\tF11");
    AppendMenuA(hDbg, MF_STRING, IDM_DBG_STOP, g_hinglishUi ? "Debug Roko\tShift+F6" : "Stop Debugging\tShift+F6");
    AppendMenuA(hBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hDbg), g_hinglishUi ? "&Debug Karo" : "&Debug");

    HMENU hHelp = CreatePopupMenu();
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_DOCS, g_hinglishUi ? "Seekhna Shuru Karo (Docs)" : "Open Documentation");
    AppendMenuA(hHelp, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_EX_MARIO, g_hinglishUi ? "Examples: 2D Mario Game" : "Load Example: 2D Mario Game");
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_EX_WEB, g_hinglishUi ? "Examples: Web Server" : "Load Example: Web Server");
    AppendMenuA(hHelp, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_LANG_TOGGLE, g_hinglishUi ? "Interface Language: English" : "Interface Language: Hinglish (Default)");
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_ABOUT, "About Naag Studio 2.0");
    AppendMenuA(hBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hHelp), g_hinglishUi ? "&Seekho / Help" : "&Help");

    return hBar;
}

void layoutWindow(int w, int h) {
    const int sidebarW = 220;
    const int toolbarH = 38;
    const int statusH = 24;
    const int termTotalH = 185;
    const int termHdrH = 24;
    const int sideHdrH = 28;
    const int gutterW = 48;

    int contentH = h - statusH;
    if (contentH < 120) contentH = 120;

    int rightX = sidebarW;
    int rightW = (w > sidebarW) ? (w - sidebarW) : 0;
    int editorH = contentH - toolbarH - termTotalH;
    if (editorH < 80) editorH = 80;
    int termY = toolbarH + editorH;

    if (g_sidebarHdr) MoveWindow(g_sidebarHdr, 0, 0, sidebarW, sideHdrH, TRUE);
    if (g_sidebarList) MoveWindow(g_sidebarList, 0, sideHdrH, sidebarW, contentH - sideHdrH, TRUE);

    int btnRunW = 92;
    int btnChkW = 82;
    int btnCmpW = 96;
    int btnStpW = 68;
    int pad = 5;
    int btnsTotal = btnRunW + btnChkW + btnCmpW + btnStpW + pad * 5;
    int tabW = rightW - btnsTotal;
    if (tabW < 60) tabW = 60;

    if (g_tabBar) MoveWindow(g_tabBar, rightX, 0, tabW + pad, toolbarH, TRUE);
    int bx = rightX + tabW + pad * 2;
    if (g_btnRun)     { MoveWindow(g_btnRun, bx, 5, btnRunW, toolbarH - 10, TRUE); bx += btnRunW + pad; }
    if (g_btnCheck)   { MoveWindow(g_btnCheck, bx, 5, btnChkW, toolbarH - 10, TRUE); bx += btnChkW + pad; }
    if (g_btnCompile) { MoveWindow(g_btnCompile, bx, 5, btnCmpW, toolbarH - 10, TRUE); bx += btnCmpW + pad; }
    if (g_btnStop)    { MoveWindow(g_btnStop, bx, 5, btnStpW, toolbarH - 10, TRUE); }

    if (g_gutter) MoveWindow(g_gutter, rightX, toolbarH, gutterW, editorH, TRUE);
    if (g_editor) MoveWindow(g_editor, rightX + gutterW, toolbarH, std::max(40, rightW - gutterW), editorH, TRUE);
    if (g_termHdr) MoveWindow(g_termHdr, rightX, termY, rightW, termHdrH, TRUE);
    if (g_termEdit) MoveWindow(g_termEdit, rightX, termY + termHdrH, rightW, termTotalH - termHdrH, TRUE);
    if (g_statusBar) MoveWindow(g_statusBar, 0, h - statusH, w, statusH, TRUE);
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_mainWnd = hwnd;

            WNDCLASSA gc{};
            gc.lpfnWndProc = GutterProc;
            gc.hInstance = g_hInst;
            gc.lpszClassName = "NaagGutterClass";
            gc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
            RegisterClassA(&gc);

            WNDCLASSA tc{};
            tc.lpfnWndProc = TabBarProc;
            tc.hInstance = g_hInst;
            tc.lpszClassName = "NaagTabBarClass";
            tc.hCursor = LoadCursorA(nullptr, IDC_HAND);
            RegisterClassA(&tc);

            g_sidebarHdr = CreateWindowExA(
                0, "STATIC", "  EXPLORER - .NG FILES",
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                0, 0, 220, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SIDEBAR_HDR)), g_hInst, nullptr);
            SendMessageA(g_sidebarHdr, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);

            g_sidebarList = CreateWindowExA(
                0, "LISTBOX", "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                0, 28, 220, 400, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SIDEBAR_LIST)), g_hInst, nullptr);
            SendMessageA(g_sidebarList, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);

            g_tabBar = CreateWindowExA(
                0, "NaagTabBarClass", "",
                WS_CHILD | WS_VISIBLE,
                220, 0, 340, 38, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TAB_BAR)), g_hInst, nullptr);

            g_btnRun = CreateWindowExA(
                0, "BUTTON", "> Chalao (F5)",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                560, 5, 92, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_RUN)), g_hInst, nullptr);
            g_btnCheck = CreateWindowExA(
                0, "BUTTON", "Samjho (F7)",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                657, 5, 82, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_CHECK)), g_hInst, nullptr);
            g_btnCompile = CreateWindowExA(
                0, "BUTTON", "Build .ngc",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                744, 5, 96, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_COMPILE)), g_hInst, nullptr);
            g_btnStop = CreateWindowExA(
                0, "BUTTON", "Stop",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                845, 5, 68, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_STOP)), g_hInst, nullptr);

            g_gutter = CreateWindowExA(
                0, "NaagGutterClass", "",
                WS_CHILD | WS_VISIBLE,
                220, 38, 48, 360, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_GUTTER)), g_hInst, nullptr);

            const char* richClass = g_hRichEdit ? "RICHEDIT50W" : "EDIT";
            g_editor = CreateWindowExA(
                0, richClass, "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
                    ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN,
                268, 38, 552, 360, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EDITOR_RICH)), g_hInst, nullptr);
            SendMessageA(g_editor, WM_SETFONT, reinterpret_cast<WPARAM>(g_codeFont), TRUE);
            g_origEditorProc = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrA(g_editor, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditorSubProc)));

            if (g_hRichEdit) {
                SendMessageA(g_editor, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
                SendMessageA(g_editor, EM_SETBKGNDCOLOR, 0, static_cast<LPARAM>(COL_BG_EDITOR));
                SendMessageA(g_editor, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE | ENM_SCROLL);
                CHARFORMATA cf{};
                cf.cbSize = sizeof(cf);
                cf.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
                cf.crTextColor = COL_SYN_DEFAULT;
                cf.yHeight = 220;
                lstrcpynA(cf.szFaceName, "Consolas", LF_FACESIZE);
                SendMessageA(g_editor, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&cf));
            }

            g_acList = CreateWindowExA(
                WS_EX_TOOLWINDOW, "LISTBOX", "",
                WS_CHILD | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                0, 0, 220, 120, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_AC_LIST)), g_hInst, nullptr);
            SendMessageA(g_acList, WM_SETFONT, reinterpret_cast<WPARAM>(g_codeFont), TRUE);

            g_termHdr = CreateWindowExA(
                0, "STATIC", "  OUTPUT DEKHO / GALTIYAN (DIAGNOSTICS) - NVM v1.0.0",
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
                0, "STATIC", "  Naag (.ng)  |  Ln: 1, Col: 1  |  NVM v1.0.0 Ready",
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                0, 580, 820, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_STATUS_BAR)), g_hInst, nullptr);
            SendMessageA(g_statusBar, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);

            populateSidebar();
            appendTerminalText("Naag Studio 2.0 Ready (NVM v1.0.0). F5 Run | F7 Check Syntax | F6 Debug | F9 Breakpoint | Ctrl+Space Autocomplete.\n");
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
            if (dis && (dis->CtlID == IDC_BTN_RUN || dis->CtlID == IDC_BTN_COMPILE ||
                        dis->CtlID == IDC_BTN_CHECK || dis->CtlID == IDC_BTN_STOP)) {
                COLORREF bg = COL_BG_BTN_CMP;
                if (dis->CtlID == IDC_BTN_RUN) bg = COL_BG_BTN_RUN;
                else if (dis->CtlID == IDC_BTN_STOP) bg = COL_BG_BTN_STOP;
                if (dis->itemState & ODS_SELECTED) bg = RGB(0x28, 0x2a, 0x2e);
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
            if (ctrl == g_sidebarHdr) {
                SetTextColor(hdc, COL_FG_MUTED);
                SetBkColor(hdc, COL_BG_SIDEBAR);
                return reinterpret_cast<INT_PTR>(g_brSidebar);
            }
            break;
        }
        case WM_NOTIFY: {
            NMHDR* nm = reinterpret_cast<NMHDR*>(lParam);
            if (nm && nm->hwndFrom == g_editor && (nm->code == EN_SELCHANGE || nm->code == EN_VSCROLL)) {
                updateStatusAndTitle();
            }
            return 0;
        }
        case WM_APP_TERM_APPEND: {
            std::string* chunk = reinterpret_cast<std::string*>(lParam);
            if (chunk) { appendTerminalText(*chunk); delete chunk; }
            return 0;
        }
        case WM_APP_DIAG_STATUS: {
            std::string* st = reinterpret_cast<std::string*>(lParam);
            if (st) {
                if (wParam == 1) g_vmStatus = *st;
                else g_diagSummary = *st;
                delete st;
                updateStatusAndTitle();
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
            if (id == IDC_AC_LIST && code == LBN_DBLCLK) {
                acceptAutocomplete();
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
                case IDM_FILE_NEW: newFile(); return 0;
                case IDM_FILE_OPEN: openFileDialog(); return 0;
                case IDM_FILE_SAVE: saveCurrentFile(false); return 0;
                case IDM_FILE_SAVEAS: saveCurrentFile(true); return 0;
                case IDM_FILE_CLOSE_TAB: closeCurrentTab(); return 0;
                case IDM_FILE_EXIT: PostMessageA(hwnd, WM_CLOSE, 0, 0); return 0;
                case IDM_EDIT_UNDO: SendMessageA(g_editor, EM_UNDO, 0, 0); return 0;
                case IDM_EDIT_CUT: SendMessageA(g_editor, WM_CUT, 0, 0); return 0;
                case IDM_EDIT_COPY: SendMessageA(g_editor, WM_COPY, 0, 0); return 0;
                case IDM_EDIT_PASTE: SendMessageA(g_editor, WM_PASTE, 0, 0); return 0;
                case IDM_EDIT_SELALL: SendMessageA(g_editor, EM_SETSEL, 0, -1); return 0;
                case IDM_EDIT_FIND: findAndReplaceDialog(); return 0;
                case IDM_EDIT_GOTO: goToLineDialog(); return 0;
                case IDM_EDIT_AUTOCOMPLETE: triggerAutocomplete(true); return 0;
                case IDC_BTN_RUN:
                case IDM_RUN_CODE: runNvmInTerminal(false); return 0;
                case IDC_BTN_CHECK:
                case IDM_RUN_CHECK: runDiagnosticsCheck(); return 0;
                case IDC_BTN_COMPILE:
                case IDM_RUN_COMPILE: runNvmInTerminal(true); return 0;
                case IDC_BTN_STOP:
                case IDM_RUN_STOP: stopRunningProcess(); return 0;
                case IDM_RUN_CLEAR: SetWindowTextA(g_termEdit, ""); return 0;
                case IDM_DBG_TOGGLE_BP: toggleBreakpointAtCaret(); return 0;
                case IDM_DBG_START_CONT: startOrContinueDebug(); return 0;
                case IDM_DBG_STEP_OVER:
                    if (g_dapRunning.load()) sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"next\"}");
                    return 0;
                case IDM_DBG_STEP_INTO:
                    if (g_dapRunning.load()) sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"stepIn\"}");
                    return 0;
                case IDM_DBG_STOP: stopDapSession(); return 0;
                case IDM_HELP_DOCS: openDocumentation(); return 0;
                case IDM_HELP_EX_MARIO: loadBuiltInExample("06_mario_game.ng"); return 0;
                case IDM_HELP_EX_WEB: loadBuiltInExample("04_csv_and_web.ng"); return 0;
                case IDM_HELP_LANG_TOGGLE: {
                    g_hinglishUi = !g_hinglishUi;
                    HMENU oldMenu = GetMenu(hwnd);
                    SetMenu(hwnd, createStudioMenu());
                    if (oldMenu) DestroyMenu(oldMenu);
                    DrawMenuBar(hwnd);
                    SetWindowTextA(g_btnRun, g_hinglishUi ? "> Chalao (F5)" : "> Run (F5)");
                    SetWindowTextA(g_btnCheck, g_hinglishUi ? "Samjho (F7)" : "Check (F7)");
                    SetWindowTextA(g_termHdr, g_hinglishUi
                        ? "  OUTPUT DEKHO / GALTIYAN (DIAGNOSTICS) - NVM v1.0.0"
                        : "  OUTPUT / DIAGNOSTICS / DAP TERMINAL - NVM v1.0.0");
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                case IDM_HELP_ABOUT:
                    MessageBoxA(hwnd,
                        "Naag Studio 2.0 — Official Naag IDE (NVM v1.0.0)\n\n"
                        "Dark Win32 IDE with line numbers, multi-tab workspace,\n"
                        "syntax highlighting, autocomplete, nvm check diagnostics,\n"
                        "and DAP debugging.\n\nCreated by Anuj Rawal | A.R. Labs",
                        "About Naag Studio 2.0", MB_OK | MB_ICONINFORMATION);
                    return 0;
            }
            break;
        }
        case WM_CLOSE: {
            syncActiveTabFromEditor();
            for (const auto& t : g_tabs) {
                if (t.modified) {
                    std::string name = t.filePath.empty() ? "untitled.ng" : getFileName(t.filePath);
                    int ans = MessageBoxA(hwnd, ("Save changes to " + name + "?").c_str(),
                                          "Naag Studio", MB_YESNOCANCEL | MB_ICONQUESTION);
                    if (ans == IDCANCEL) return 0;
                    if (ans == IDYES) {
                        if (!saveCurrentFile(false)) return 0;
                    }
                    break;
                }
            }
            stopDapSession();
            stopRunningProcess();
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
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') return s.substr(1, s.size() - 2);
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

    g_codeFont = CreateFontA(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
    g_termFont = CreateFontA(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
    g_uiFont = CreateFontA(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    g_uiBoldFont = CreateFontA(-13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");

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
        0, "NaagStudioMainClass", "Naag Studio 2.0 - Official Naag IDE (NVM v1.0.0)",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1200, 760,
        nullptr, createStudioMenu(), hInstance, nullptr);
    if (!hwnd) return 1;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    if (lpCmdLine && lpCmdLine[0] != '\0') {
        std::string arg = stripQuotes(lpCmdLine);
        if (!arg.empty() && fileExists(arg)) loadFileIntoEditor(arg);
        else newFile();
    } else {
        std::string defaultEx = g_exeDir + "\\..\\examples\\01_basics.ng";
        if (fileExists(defaultEx)) loadFileIntoEditor(defaultEx);
        else newFile();
    }

    ACCEL accels[] = {
        {FCONTROL | FVIRTKEY, 'N', IDM_FILE_NEW},
        {FCONTROL | FVIRTKEY, 'O', IDM_FILE_OPEN},
        {FCONTROL | FVIRTKEY, 'S', IDM_FILE_SAVE},
        {FCONTROL | FVIRTKEY, 'W', IDM_FILE_CLOSE_TAB},
        {FCONTROL | FVIRTKEY, 'B', IDM_RUN_COMPILE},
        {FCONTROL | FVIRTKEY, 'F', IDM_EDIT_FIND},
        {FCONTROL | FVIRTKEY, 'G', IDM_EDIT_GOTO},
        {FCONTROL | FVIRTKEY, VK_SPACE, IDM_EDIT_AUTOCOMPLETE},
        {FCONTROL | FVIRTKEY, 'A', IDM_EDIT_SELALL},
        {FVIRTKEY, VK_F5, IDM_RUN_CODE},
        {FSHIFT | FVIRTKEY, VK_F5, IDM_RUN_STOP},
        {FVIRTKEY, VK_F7, IDM_RUN_CHECK},
        {FVIRTKEY, VK_F6, IDM_DBG_START_CONT},
        {FSHIFT | FVIRTKEY, VK_F6, IDM_DBG_STOP},
        {FVIRTKEY, VK_F9, IDM_DBG_TOGGLE_BP},
        {FVIRTKEY, VK_F10, IDM_DBG_STEP_OVER},
        {FVIRTKEY, VK_F11, IDM_DBG_STEP_INTO}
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
