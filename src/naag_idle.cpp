#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <richedit.h>
#include <shellapi.h>
#include <oleacc.h>
#include <initguid.h>

#include "naag_keywords.hpp"
#include "studio_beginner.hpp"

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
constexpr int IDM_MODE_TOGGLE       = 4006;
constexpr int IDM_VIEW_HOME         = 4007;
constexpr int IDM_VIEW_GALLERY      = 4008;
constexpr int IDM_VIEW_EXPLAIN_LINE = 4009;
constexpr int IDM_VIEW_STEP_VIS     = 4010;
constexpr int IDM_VIEW_FONT_INC     = 4011;
constexpr int IDM_VIEW_FONT_DEC     = 4012;
constexpr int IDM_VIEW_HIGH_CONTRAST= 4013;
constexpr int IDM_VIEW_REDUCED_MOTION=4014;
constexpr int IDM_VIEW_RESET_PREFS  = 4015;
constexpr int IDM_HELP_TECH_ERR     = 4016;
constexpr int IDM_TERM_COPY         = 4017;
constexpr int IDM_VIEW_EXERCISES    = 4018;
constexpr int IDM_VIEW_PROJECTS     = 4019;
constexpr int IDM_VIEW_PACE_CYCLE   = 4020;
constexpr int IDM_VIEW_PROG_RESET   = 4021;
constexpr int IDM_VIEW_PROG_EXPORT  = 4022;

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
naag::studio::StudioPrefs g_prefs;
naag::studio::LearningProgress g_progress;
bool g_hinglishUi = true;
bool g_showTechErr = true;
std::string g_lastRunOutput;

void setAccessibleName(HWND ctrl, const wchar_t* name) {
    if (!ctrl || !name) return;
    IAccPropServices* acc = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_AccPropServices, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_IAccPropServices, reinterpret_cast<void**>(&acc))) && acc) {
        acc->SetHwndPropStr(ctrl, OBJID_CLIENT, CHILDID_SELF, PROPID_ACC_NAME, name);
        acc->Release();
    }
}

std::string formatDapChunk(const std::string& chunk) {
    std::ostringstream out;
    size_t pos = 0;
    bool parsedAny = false;
    while (pos < chunk.size()) {
        size_t hdr = chunk.find("Content-Length:", pos);
        if (hdr == std::string::npos) break;
        size_t nl = chunk.find("\r\n\r\n", hdr);
        if (nl == std::string::npos) break;
        size_t bodyStart = nl + 4;
        int len = 0;
        try { len = std::stoi(chunk.substr(hdr + 15, nl - (hdr + 15))); } catch (...) { break; }
        if (len <= 0 || bodyStart + static_cast<size_t>(len) > chunk.size()) break;
        std::string json = chunk.substr(bodyStart, static_cast<size_t>(len));
        pos = bodyStart + static_cast<size_t>(len);
        parsedAny = true;

        if (json.find("\"command\":\"stackTrace\"") != std::string::npos) {
            auto lp = json.find("\"line\":");
            auto np = json.find("\"name\":\"");
            if (lp != std::string::npos) {
                int ln = 0;
                try { ln = std::stoi(json.substr(lp + 7)); } catch (...) {}
                std::string fn = "<shuru>";
                if (np != std::string::npos) {
                    size_t ne = json.find('"', np + 8);
                    if (ne != std::string::npos) fn = json.substr(np + 8, ne - (np + 8));
                }
                out << "[Visualizer] Current Line: " << ln << " (Function: " << fn << ")\n";
            }
        } else if (json.find("\"command\":\"variables\"") != std::string::npos) {
            auto vp = json.find("\"variables\":[");
            if (vp != std::string::npos) {
                std::string arr = json.substr(vp + 13);
                std::ostringstream vars;
                size_t p = 0;
                int count = 0;
                while (true) {
                    size_t k = arr.find("\"name\":\"", p);
                    if (k == std::string::npos) break;
                    size_t ke = arr.find('"', k + 8);
                    size_t v = arr.find("\"value\":\"", ke);
                    if (ke == std::string::npos || v == std::string::npos) break;
                    size_t ve = arr.find('"', v + 9);
                    if (ve == std::string::npos) break;
                    if (count++ > 0) vars << ", ";
                    vars << arr.substr(k + 8, ke - (k + 8)) << " = " << arr.substr(v + 9, ve - (v + 9));
                    p = ve + 1;
                }
                out << "[Visualizer] Variables: " << (count > 0 ? vars.str() : "(none)") << "\n";
            }
        } else if (json.find("\"event\":\"output\"") != std::string::npos) {
            auto op = json.find("\"output\":\"");
            if (op != std::string::npos) {
                size_t oe = json.find('"', op + 10);
                if (oe != std::string::npos) out << "[Program Output] " << json.substr(op + 10, oe - (op + 10)) << "\n";
            }
        } else if (json.find("\"event\":\"terminated\"") != std::string::npos) {
            out << "[Visualizer] Execution finished.\n";
        }
    }
    if (!parsedAny) return "[DAP] " + chunk + "\n";
    return out.str();
}

HMENU createStudioMenu();
void layoutWindow(int w, int h);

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
    if (!g_prefs.reducedMotion) {
        SendMessageA(g_termEdit, EM_SCROLLCARET, 0, 0);
    } else {
        SendMessageA(g_termEdit, WM_VSCROLL, SB_BOTTOM, 0);
    }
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

bool writeEditorToPath(const std::string& path, bool showError = true) {
    std::string normalized = normalizeLf(getRichEditTextExact());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (showError) {
            MessageBoxA(g_mainWnd, ("Failed to save file:\n" + path).c_str(), "Save Error", MB_OK | MB_ICONERROR);
        }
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
        if (writeEditorToPath(g_currentFile, false)) {
            runDiagnosticsCheck();
            return true;
        }
        // Read-only location (e.g., Program Files\...\examples): fall back to Save As in Documents\NaagPrograms
        forceDialog = true;
    }
    char fileBuf[MAX_PATH] = "untitled.ng";
    if (!g_currentFile.empty()) {
        std::string userCopy = naag::studio::getDefaultUserProgramsDir() + "\\" + getFileName(g_currentFile);
        lstrcpynA(fileBuf, forceDialog && !g_currentFile.empty() ? userCopy.c_str() : g_currentFile.c_str(), MAX_PATH);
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
    if (g_isModified || g_currentFile.empty()) {
        if (!saveCurrentFile(false)) return;
    }
    if (!fileExists(g_nvmPath)) {
        appendTerminalText("[Error] nvm.exe not found at: " + g_nvmPath + "\n");
        return;
    }

    g_lastRunOutput.clear();
    g_vmStatus = compileOnly
        ? (g_hinglishUi ? "Bytecode ban raha hai..." : "Compiling...")
        : (g_hinglishUi ? "Program chal raha hai..." : "Running...");
    updateStatusAndTitle();

    std::string header = compileOnly
        ? "\n> nvm compile \"" + g_currentFile + "\"\n"
        : (g_hinglishUi ? "\n--- Program chal raha hai... ---\n" : "\n--- Running program... ---\n");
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
    HANDLE hProc = nullptr;
    {
        std::lock_guard<std::mutex> lk(g_dapMutex);
        if (g_dapWritePipe) { CloseHandle(g_dapWritePipe); g_dapWritePipe = nullptr; }
        hProc = g_dapProcHandle;
        g_dapProcHandle = nullptr;
    }
    if (hProc) {
        if (WaitForSingleObject(hProc, 150) == WAIT_TIMEOUT) {
            TerminateProcess(hProc, 0);
        }
    }
    g_dapRunning = false;
    g_vmStatus = "NVM v1.0.0 Ready";
    updateStatusAndTitle();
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
    if (g_isModified || g_currentFile.empty()) {
        if (!saveCurrentFile(false)) return;
    }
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
            std::string formatted = formatDapChunk(chunk);
            if (!formatted.empty()) {
                std::string* msg = new std::string(formatted);
                PostMessageA(g_mainWnd, WM_APP_TERM_APPEND, 0, reinterpret_cast<LPARAM>(msg));
            }
            if (chunk.find("\"event\":\"stopped\"") != std::string::npos) {
                sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"stackTrace\",\"arguments\":{\"threadId\":1}}");
                sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"variables\",\"arguments\":{\"variablesReference\":2}}");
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
    int uiPt = std::clamp(g_prefs.fontSizePt - 1, 10, 20);
    int scale = std::max(0, uiPt - 12);
    int dw = 340 + scale * 16;
    int dh = 148 + scale * 6;
    WNDCLASSA wc{};
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = g_hInst;
    wc.lpszClassName = "NaagSimpleInputClass";
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    RegisterClassA(&wc);
    EnableWindow(g_mainWnd, FALSE);
    HWND dlg = CreateWindowExA(WS_EX_DLGMODALFRAME, "NaagSimpleInputClass", title,
                               WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                               300, 240, dw, dh, g_mainWnd, nullptr, g_hInst, nullptr);
    if (!dlg) { EnableWindow(g_mainWnd, TRUE); return ""; }
    int promptH = 22 + scale * 2;
    int editH = 26 + scale * 2;
    int btnH = 28 + scale * 2;
    int btnW = 84 + scale * 4;
    HWND lbl = CreateWindowExA(0, "STATIC", prompt, WS_CHILD | WS_VISIBLE, 14, 12, dw - 34, promptH, dlg, nullptr, g_hInst, nullptr);
    st.edit = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", defVal, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                              14, 16 + promptH, dw - 34, editH, dlg, reinterpret_cast<HMENU>(101), g_hInst, nullptr);
    HWND okBtn = CreateWindowExA(0, "BUTTON", "OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                 dw - 20 - btnW * 2 - 10, 26 + promptH + editH, btnW, btnH, dlg, reinterpret_cast<HMENU>(IDOK), g_hInst, nullptr);
    HWND cancelBtn = CreateWindowExA(0, "BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                     dw - 20 - btnW, 26 + promptH + editH, btnW, btnH, dlg, reinterpret_cast<HMENU>(IDCANCEL), g_hInst, nullptr);
    if (g_uiFont) {
        SendMessageA(lbl, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
        SendMessageA(st.edit, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
        SendMessageA(okBtn, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
        SendMessageA(cancelBtn, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
    }
    SetFocus(st.edit);
    SendMessageA(st.edit, EM_SETSEL, 0, -1);

    MSG m;
    while (!st.done && IsWindow(dlg) && GetMessageA(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_COMMAND && m.hwnd == dlg) {
            if (LOWORD(m.wParam) == IDOK) {
                char buf[256] = "";
                GetWindowTextA(st.edit, buf, sizeof(buf));
                st.result = buf;
                st.done = true;
                break;
            }
            if (LOWORD(m.wParam) == IDCANCEL) {
                st.done = true;
                break;
            }
        }
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) {
            st.done = true;
            break;
        }
        if (m.message == WM_KEYDOWN && m.wParam == VK_RETURN && GetFocus() != cancelBtn) {
            char buf[256] = "";
            GetWindowTextA(st.edit, buf, sizeof(buf));
            st.result = buf;
            st.done = true;
            break;
        }
        if (!IsDialogMessageA(dlg, &m)) {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
    if (IsWindow(dlg)) DestroyWindow(dlg);
    EnableWindow(g_mainWnd, TRUE);
    SetForegroundWindow(g_mainWnd);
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
        if (wParam == VK_TAB && (GetKeyState(VK_CONTROL) & 0x8000)) {
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            HWND next = GetNextDlgTabItem(g_mainWnd, hwnd, shift ? TRUE : FALSE);
            if (next) SetFocus(next);
            return 0;
        }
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
        HBRUSH bg = CreateSolidBrush(g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : COL_BG_GUTTER);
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
                SetTextColor(hdc, (ln == curLine) ? (g_prefs.highContrast ? RGB(0xff, 0xff, 0x00) : COL_FG_WHITE)
                                                    : (g_prefs.highContrast ? RGB(0xd0, 0xd0, 0xd0) : COL_FG_GUTTER));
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
        HBRUSH bg = CreateSolidBrush(g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : COL_BG_TABBAR);
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);
        SelectObject(hdc, g_uiFont);
        SetBkMode(hdc, TRANSPARENT);
        int x = 0;
        for (size_t i = 0; i < g_tabs.size(); ++i) {
            std::string name = g_tabs[i].filePath.empty() ? "untitled.ng" : getFileName(g_tabs[i].filePath);
            if (g_tabs[i].modified) name = "*" + name;
            int tabW = std::min(190, std::max(95, static_cast<int>(name.size()) * 9 + 28));
            RECT tr{x, 0, x + tabW, rc.bottom};
            COLORREF activeBg = g_prefs.highContrast ? RGB(0x00, 0x20, 0x40) : COL_BG_EDITOR;
            COLORREF inactiveBg = g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : COL_BG_TABBAR;
            HBRUSH tbr = CreateSolidBrush(static_cast<int>(i) == g_activeTab ? activeBg : inactiveBg);
            FillRect(hdc, &tr, tbr);
            DeleteObject(tbr);
            SetTextColor(hdc, static_cast<int>(i) == g_activeTab ? (g_prefs.highContrast ? RGB(0xff, 0xff, 0x00) : COL_FG_WHITE)
                                                                 : (g_prefs.highContrast ? RGB(0xff, 0xff, 0xff) : COL_FG_GUTTER));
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
std::string resolveStudioResourceDir(const std::string& sub) {
    if (dirExists(g_exeDir + "\\" + sub)) return g_exeDir + "\\" + sub;
    if (dirExists(g_exeDir + "\\..\\" + sub)) return g_exeDir + "\\..\\" + sub;
    if (const char* nh = std::getenv("NAAG_HOME")) {
        std::string p = std::string(nh) + "\\" + sub;
        if (dirExists(p)) return p;
    }
    return sub;
}

void copyTerminalOutput(HWND hwnd) {
    int len = GetWindowTextLengthA(g_termEdit);
    if (len <= 0) return;
    std::string buf(static_cast<size_t>(len) + 1, '\0');
    GetWindowTextA(g_termEdit, &buf[0], len + 1);
    buf.resize(static_cast<size_t>(len));
    if (OpenClipboard(hwnd)) {
        EmptyClipboard();
        HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, buf.size() + 1);
        if (hg) {
            void* dst = GlobalLock(hg);
            if (dst) {
                std::memcpy(dst, buf.c_str(), buf.size() + 1);
                GlobalUnlock(hg);
                SetClipboardData(CF_TEXT, hg);
            } else {
                GlobalFree(hg);
            }
        }
        CloseClipboard();
    }
}

void applyStudioPreferences(HWND hwnd) {
    g_hinglishUi = g_prefs.hinglishUi;
    HDC hdc = GetDC(hwnd);
    int logY = GetDeviceCaps(hdc, LOGPIXELSY);
    ReleaseDC(hwnd, hdc);

    int px = -MulDiv(g_prefs.fontSizePt, logY, 72);
    int uiPt = std::clamp(g_prefs.fontSizePt - 1, 10, 20);
    int uiPx = -MulDiv(uiPt, logY, 72);

    if (g_codeFont) DeleteObject(g_codeFont);
    g_codeFont = CreateFontA(px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
    if (g_termFont) DeleteObject(g_termFont);
    g_termFont = CreateFontA(px + 1, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
    if (g_uiFont) DeleteObject(g_uiFont);
    g_uiFont = CreateFontA(uiPx, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    if (g_uiBoldFont) DeleteObject(g_uiBoldFont);
    g_uiBoldFont = CreateFontA(uiPx, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");

    if (g_brSidebar) DeleteObject(g_brSidebar);
    if (g_brTerminal) DeleteObject(g_brTerminal);
    if (g_brStatus) DeleteObject(g_brStatus);
    if (g_brEditorBg) DeleteObject(g_brEditorBg);
    g_brSidebar  = CreateSolidBrush(g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : COL_BG_SIDEBAR);
    g_brTerminal = CreateSolidBrush(g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : COL_BG_TERMINAL);
    g_brStatus   = CreateSolidBrush(g_prefs.highContrast ? RGB(0x00, 0x00, 0x80) : COL_BG_STATUS);
    g_brEditorBg = CreateSolidBrush(g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : COL_BG_EDITOR);

    if (g_editor) {
        SendMessageA(g_editor, WM_SETFONT, reinterpret_cast<WPARAM>(g_codeFont), TRUE);
        if (g_hRichEdit) {
            SendMessageA(g_editor, EM_SETBKGNDCOLOR, 0,
                static_cast<LPARAM>(g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : COL_BG_EDITOR));
            CHARFORMATA cf{};
            cf.cbSize = sizeof(cf);
            cf.dwMask = CFM_SIZE | CFM_COLOR;
            cf.yHeight = g_prefs.fontSizePt * 20;
            cf.crTextColor = g_prefs.highContrast ? RGB(0xFF, 0xFF, 0xFF) : COL_SYN_DEFAULT;
            SendMessageA(g_editor, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&cf));
            applySyntaxHighlighting();
        }
    }
    if (g_termEdit) SendMessageA(g_termEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_termFont), TRUE);
    if (g_btnRun) SendMessageA(g_btnRun, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);
    if (g_btnCheck) SendMessageA(g_btnCheck, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);
    if (g_btnCompile) SendMessageA(g_btnCompile, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);
    if (g_btnStop) SendMessageA(g_btnStop, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);
    if (g_termHdr) SendMessageA(g_termHdr, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);
    if (g_statusBar) SendMessageA(g_statusBar, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
    if (g_sidebarHdr) SendMessageA(g_sidebarHdr, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);
    if (g_sidebarList) SendMessageA(g_sidebarList, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);

    int showAdv = g_prefs.beginnerMode ? SW_HIDE : SW_SHOW;
    if (g_sidebarHdr) ShowWindow(g_sidebarHdr, showAdv);
    if (g_sidebarList) ShowWindow(g_sidebarList, showAdv);
    if (g_btnCompile) ShowWindow(g_btnCompile, showAdv);

    HMENU oldMenu = GetMenu(hwnd);
    SetMenu(hwnd, createStudioMenu());
    if (oldMenu) DestroyMenu(oldMenu);
    DrawMenuBar(hwnd);

    if (g_btnRun) SetWindowTextA(g_btnRun, g_hinglishUi ? (g_prefs.beginnerMode ? "> Program Chalao" : "> Chalao (F5)") : "> Run (F5)");
    if (g_btnCheck) SetWindowTextA(g_btnCheck, g_prefs.beginnerMode ? (g_hinglishUi ? "Code Samjho" : "Explain Code") : "Check (F7)");
    if (g_termHdr) SetWindowTextA(g_termHdr, g_hinglishUi
        ? "  OUTPUT DEKHO / GALTIYAN (DIAGNOSTICS) - NVM"
        : "  OUTPUT / DIAGNOSTICS / DAP TERMINAL - NVM v1.0.0");

    RECT rc{};
    GetClientRect(hwnd, &rc);
    layoutWindow(rc.right - rc.left, rc.bottom - rc.top);
    updateStatusAndTitle();
    InvalidateRect(hwnd, nullptr, TRUE);
}

void guidedNewProgram(HWND hwnd) {
    std::string name = showSimpleInputBox(
        g_hinglishUi ? "Naya Program Banao" : "New Program",
        g_hinglishUi ? "Apne naye program ka naam likho (jaise: mera_program):" : "Enter program name:",
        "mera_program");
    if (name.empty()) return;
    std::string clean;
    for (char c : name) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-') clean.push_back(c);
    }
    if (clean.empty()) clean = "mera_program";
    std::string dir = g_prefs.lastProjectDir.empty() ? naag::studio::getDefaultUserProgramsDir() : g_prefs.lastProjectDir;
    CreateDirectoryA(dir.c_str(), nullptr);
    std::string fullPath = dir + "\\" + clean + ".ng";
    if (fileExists(fullPath)) {
        int ans = MessageBoxA(hwnd,
            (clean + ".ng pehle se maujood hai. Kya aap ise replace karna chahte hain?").c_str(),
            "Naag Studio", MB_YESNO | MB_ICONQUESTION);
        if (ans != IDYES) return;
    }
    std::string starter =
        "// " + clean + ".ng - N.A.A.G. Beginner Program\n"
        "shuru\n"
        "    maan_lo naam = \"Dost\"\n"
        "    dikhao \"Namaste \" + naam + \"!\"\n"
        "khatam\n";
    std::ofstream out(fullPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        MessageBoxA(hwnd, ("File ban nahi paayi: " + fullPath).c_str(), "Naag Studio", MB_OK | MB_ICONERROR);
        return;
    }
    out.write(starter.data(), static_cast<std::streamsize>(starter.size()));
    out.close();
    loadFileIntoEditor(fullPath);
}

void showCodeExplanation(HWND hwnd) {
    DWORD selStart = 0, selEnd = 0;
    SendMessageA(g_editor, EM_GETSEL, reinterpret_cast<WPARAM>(&selStart), reinterpret_cast<LPARAM>(&selEnd));
    LRESULT lineIdx = SendMessageA(g_editor, EM_LINEFROMCHAR, selStart, 0);
    std::string txt = getRichEditTextExact();
    std::istringstream ss(txt);
    std::string lineStr;
    LRESULT cur = 0;
    while (std::getline(ss, lineStr)) {
        if (cur == lineIdx) break;
        ++cur;
    }
    std::string exp = naag::studio::explainNaagLine(lineStr, g_hinglishUi);
    std::string msg = (g_hinglishUi ? "Chuni hui line:\n  " : "Selected line:\n  ") + lineStr +
                      "\n\n" + (g_hinglishUi ? "Matlab:\n" : "Explanation:\n") + exp;
    MessageBoxA(hwnd, msg.c_str(), g_hinglishUi ? "Code Samjho - Line Explanation" : "Explain Line", MB_OK | MB_ICONINFORMATION);
}

std::string runCodeStringWithNvm(const std::string& rawCode, int& exitCodeOut) {
    exitCodeOut = -1;
    if (!fileExists(g_nvmPath)) return "nvm.exe not found";
    char tmpDir[MAX_PATH] = "";
    GetTempPathA(MAX_PATH, tmpDir);
    std::string tempPath = std::string(tmpDir) + "naag_ls_run.ng";
    std::string body = normalizeLf(rawCode);
    {
        std::ofstream out(tempPath, std::ios::binary | std::ios::trunc);
        if (!out) return "Failed to create temp file";
        out.write(body.data(), static_cast<std::streamsize>(body.size()));
    }

    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return "";
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr;
    si.hStdError = wr;
    PROCESS_INFORMATION pi{};
    std::string cmd = "\"" + g_nvmPath + "\" \"" + tempPath + "\"";
    std::vector<char> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back('\0');
    BOOL ok = CreateProcessA(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
                             CREATE_NO_WINDOW, nullptr, tmpDir, &si, &pi);
    CloseHandle(wr);
    std::string output;
    if (ok) {
        char buf[1024];
        DWORD n = 0;
        while (ReadFile(rd, buf, sizeof(buf) - 1, &n, nullptr) && n > 0) {
            output.append(buf, n);
        }
        WaitForSingleObject(pi.hProcess, 5000);
        DWORD ec = 1;
        GetExitCodeProcess(pi.hProcess, &ec);
        exitCodeOut = static_cast<int>(ec);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    CloseHandle(rd);
    DeleteFileA(tempPath.c_str());
    return output;
}

void showLearningStudio(HWND parentHwnd, int initialTab) {
    constexpr int LS_TAB_LESSONS  = 9201;
    constexpr int LS_TAB_EXERCISES= 9202;
    constexpr int LS_TAB_PROJECTS = 9203;
    constexpr int LS_BTN_PACE     = 9204;
    constexpr int LS_BTN_CLOSE    = 9205;
    constexpr int LS_LIST_NAV     = 9206;
    constexpr int LS_EDIT_CONTENT = 9207;
    constexpr int LS_EDIT_CODE    = 9208;
    constexpr int LS_EDIT_OUTPUT  = 9209;
    constexpr int LS_BTN_PREV     = 9210;
    constexpr int LS_BTN_NEXT     = 9211;
    constexpr int LS_BTN_RUN      = 9212;
    constexpr int LS_BTN_CHECK    = 9213;
    constexpr int LS_BTN_HINT     = 9214;
    constexpr int LS_BTN_ANSWER   = 9215;
    constexpr int LS_BTN_LOAD_IDE = 9216;
    constexpr int LS_OPT_1        = 9221;
    constexpr int LS_OPT_4        = 9224;
    constexpr int LS_HDR_STAT     = 9230;

    struct NavRow {
        bool isHeader = false;
        int kind = 0; // 0=lesson, 1=exercise, 2=gallery, 3=project
        int itemIdx = -1;
    };

    struct StudioState {
        HWND parent = nullptr;
        int tab = 0;
        size_t curLesson = 0;
        size_t curEx = 0;
        size_t curProj = 0;
        int selectedOpt = -1;
        std::vector<naag::studio::LessonItem> lessons;
        std::vector<naag::studio::ExerciseItem> exercises;
        std::vector<naag::studio::GalleryItem> gallery;
        std::vector<naag::studio::ProjectItem> projects;
        std::vector<NavRow> navRows;
        HBRUSH brBg = nullptr;
        HBRUSH brPanel = nullptr;
        HBRUSH brHeader = nullptr;
        HWND hdrStat = nullptr;
        HWND btnTabL = nullptr, btnTabE = nullptr, btnTabP = nullptr, btnPace = nullptr, btnClose = nullptr;
        HWND navList = nullptr, contentEdit = nullptr, codeEdit = nullptr, outEdit = nullptr;
        HWND optBtns[4]{};
        HWND btnPrev = nullptr, btnNext = nullptr, btnRun = nullptr, btnCheck = nullptr;
        HWND btnHint = nullptr, btnAnswer = nullptr, btnLoadIde = nullptr;
        bool open = true;
    } st;

    st.parent = parentHwnd;
    st.tab = std::clamp(initialTab, 0, 2);
    st.lessons = naag::studio::loadLessonsFromFile(resolveStudioResourceDir("resources") + "\\lessons.txt");
    st.exercises = naag::studio::loadExercisesFromFile(resolveStudioResourceDir("resources") + "\\exercises.txt");
    st.gallery = naag::studio::loadGalleryFromDir(resolveStudioResourceDir("examples\\beginner_gallery"));
    st.projects = naag::studio::loadProjectsFromFile(resolveStudioResourceDir("resources") + "\\projects.txt");
    if (!st.lessons.empty() && g_progress.currentLesson >= 1 &&
        static_cast<size_t>(g_progress.currentLesson) <= st.lessons.size()) {
        st.curLesson = static_cast<size_t>(g_progress.currentLesson - 1);
    }

    auto rebuildBrushes = [&]() {
        if (st.brBg) DeleteObject(st.brBg);
        if (st.brPanel) DeleteObject(st.brPanel);
        if (st.brHeader) DeleteObject(st.brHeader);
        st.brBg = CreateSolidBrush(g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : RGB(0x18, 0x1a, 0x1f));
        st.brPanel = CreateSolidBrush(g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : RGB(0x1e, 0x1e, 0x1e));
        st.brHeader = CreateSolidBrush(g_prefs.highContrast ? RGB(0x00, 0x00, 0x80) : RGB(0x0b, 0x5d, 0x38));
    };
    rebuildBrushes();

    auto updateHeader = [&]() {
        const char* paceTxt = (g_prefs.learnerPace == naag::studio::LearnerPace::Young) ? "Young" :
                              (g_prefs.learnerPace == naag::studio::LearnerPace::Senior ? "Adult/Senior" : "General");
        std::ostringstream hs;
        hs << "  Seekhna Shuru Karo  |  Lessons: " << g_progress.completedLessons.size() << "/" << st.lessons.size()
           << "  |  Exercises Passed: " << g_progress.exercisesPassed
           << "  |  Projects: " << g_progress.completedProjects.size()
           << "  |  Pace: " << paceTxt;
        SetWindowTextA(st.hdrStat, hs.str().c_str());
        SetWindowTextA(st.btnPace, (std::string("Pace: ") + paceTxt).c_str());
    };

    auto populateNav = [&]() {
        SendMessageA(st.navList, LB_RESETCONTENT, 0, 0);
        st.navRows.clear();
        int selRow = -1;
        if (st.tab == 0) {
            std::string lastLevel;
            for (size_t i = 0; i < st.lessons.size(); ++i) {
                const auto& L = st.lessons[i];
                if (L.level != lastLevel) {
                    lastLevel = L.level;
                    st.navRows.push_back({true, 0, -1});
                    SendMessageA(st.navList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(("--- " + lastLevel + " ---").c_str()));
                }
                bool done = g_progress.completedLessons.count(L.number) > 0;
                std::string lbl = std::string(done ? "[x] " : "[ ] ") + std::to_string(L.number) + ". " + L.title;
                if (i == st.curLesson) selRow = static_cast<int>(st.navRows.size());
                st.navRows.push_back({false, 0, static_cast<int>(i)});
                SendMessageA(st.navList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl.c_str()));
            }
        } else if (st.tab == 1) {
            for (size_t i = 0; i < st.exercises.size(); ++i) {
                const auto& E = st.exercises[i];
                std::string lbl = "Ex " + std::to_string(E.id) + " (L" + std::to_string(E.lessonNumber) + "): " + E.type;
                if (i == st.curEx) selRow = static_cast<int>(st.navRows.size());
                st.navRows.push_back({false, 1, static_cast<int>(i)});
                SendMessageA(st.navList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl.c_str()));
            }
        } else {
            st.navRows.push_back({true, 2, -1});
            SendMessageA(st.navList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>("--- Beginner Gallery (11) ---"));
            for (size_t i = 0; i < st.gallery.size(); ++i) {
                bool done = g_progress.completedProjects.count(st.gallery[i].title) > 0;
                std::string lbl = std::string(done ? "[x] " : "[ ] ") + st.gallery[i].title;
                if (i == st.curProj) selRow = static_cast<int>(st.navRows.size());
                st.navRows.push_back({false, 2, static_cast<int>(i)});
                SendMessageA(st.navList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl.c_str()));
            }
            std::string lastLvl;
            for (size_t i = 0; i < st.projects.size(); ++i) {
                if (st.projects[i].level != lastLvl) {
                    lastLvl = st.projects[i].level;
                    st.navRows.push_back({true, 3, -1});
                    SendMessageA(st.navList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(("--- " + lastLvl + " Projects ---").c_str()));
                }
                bool done = g_progress.completedProjects.count(st.projects[i].title) > 0;
                std::string lbl = std::string(done ? "[x] " : "[ ] ") + st.projects[i].title;
                size_t pIdx = st.gallery.size() + i;
                if (pIdx == st.curProj) selRow = static_cast<int>(st.navRows.size());
                st.navRows.push_back({false, 3, static_cast<int>(i)});
                SendMessageA(st.navList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl.c_str()));
            }
        }
        if (selRow >= 0) SendMessageA(st.navList, LB_SETCURSEL, static_cast<WPARAM>(selRow), 0);
    };

    auto loadActiveItem = [&]() {
        st.selectedOpt = -1;
        updateHeader();
        for (int i = 0; i < 4; ++i) ShowWindow(st.optBtns[i], SW_HIDE);

        if (st.tab == 0 && !st.lessons.empty()) {
            const auto& L = st.lessons[st.curLesson];
            g_progress.currentLesson = L.number;
            naag::studio::saveLearningProgress(g_progress);

            std::string paceNote = L.explanation;
            if (g_prefs.learnerPace == naag::studio::LearnerPace::Young && !L.youngNote.empty()) {
                paceNote = "[Young Tip] " + L.youngNote + "\n\n" + L.explanation;
            } else if (g_prefs.learnerPace == naag::studio::LearnerPace::Senior && !L.seniorNote.empty()) {
                paceNote = "[Aaram Se Seekhein] " + L.seniorNote + "\n\n" + L.explanation;
            }

            std::ostringstream doc;
            doc << L.level << "  |  Lesson " << L.number << "/" << st.lessons.size() << ": " << L.title << "\n\n"
                << "GOAL: " << L.goal << "\n"
                << "ANALOGY: " << L.analogy << "\n\n"
                << paceNote << "\n\n"
                << "LINE-BY-LINE:\n" << L.steps << "\n\n"
                << "EXPECTED OUTPUT:\n" << L.expectedOutput << "\n\n"
                << "EXERCISE TASK:\n" << L.task << " (Expected: " << L.taskExpected << ")\n\n"
                << "COMMON MISTAKES: " << L.mistakes;
            if (!L.quizQuestion.empty() && L.quizChoices.size() >= 4) {
                doc << "\n\nKNOWLEDGE CHECK: " << L.quizQuestion;
                for (int i = 0; i < 4; ++i) {
                    SetWindowTextA(st.optBtns[i], (std::to_string(i + 1) + ") " + L.quizChoices[static_cast<size_t>(i)]).c_str());
                    ShowWindow(st.optBtns[i], SW_SHOW);
                }
            }
            SetWindowTextA(st.contentEdit, toCrLf(doc.str()).c_str());
            SetWindowTextA(st.codeEdit, toCrLf(L.code).c_str());
            SetWindowTextA(st.outEdit, toCrLf("Neeche 'Example Chalao' dabakar real NVM output dekho, ya code badal kar try karo.\nExpected:\n" + L.expectedOutput).c_str());
        } else if (st.tab == 1 && !st.exercises.empty()) {
            const auto& E = st.exercises[st.curEx];
            std::ostringstream doc;
            doc << "EXERCISE " << (st.curEx + 1) << "/" << st.exercises.size()
                << "  |  Lesson " << E.lessonNumber << "  |  Type: " << E.type << "\n\n"
                << E.prompt << "\n\n";
            if (!E.expectedStdout.empty()) doc << "EXPECTED OUTPUT: " << E.expectedStdout << "\n";
            SetWindowTextA(st.contentEdit, toCrLf(doc.str()).c_str());
            SetWindowTextA(st.codeEdit, toCrLf(E.starterCode.empty() ? "// Option neeche se chuno aur Check dabao" : E.starterCode).c_str());
            for (size_t i = 0; i < 4 && i < E.choices.size(); ++i) {
                SetWindowTextA(st.optBtns[i], (std::to_string(i + 1) + ") " + E.choices[i]).c_str());
                ShowWindow(st.optBtns[i], SW_SHOW);
            }
            SetWindowTextA(st.outEdit, toCrLf(E.choices.empty()
                ? "Code edit karo aur 'Exercise Check' dabao (real NVM se validate hoga)."
                : "Option 1-4 chuno aur 'Exercise Check' dabao.").c_str());
        } else if (st.tab == 2) {
            size_t totalP = st.gallery.size() + st.projects.size();
            if (totalP == 0) return;
            if (st.curProj >= totalP) st.curProj = 0;
            if (st.curProj < st.gallery.size()) {
                const auto& G = st.gallery[st.curProj];
                std::ostringstream doc;
                doc << "[BEGINNER PROJECT] " << G.title << " (" << G.filename << ")\n\n"
                    << "WHAT IT DOES: " << G.description << "\n"
                    << "CONCEPTS PRACTISED: " << G.concepts << "\n"
                    << "EXPECTED OUTPUT: " << G.expectedOutput << "\n\n"
                    << "HOW TO START: 'Example Chalao' dabao ya 'Load in IDE' se edit karo.";
                SetWindowTextA(st.contentEdit, toCrLf(doc.str()).c_str());
                SetWindowTextA(st.codeEdit, toCrLf(G.code).c_str());
                SetWindowTextA(st.outEdit, toCrLf("Expected: " + G.expectedOutput).c_str());
            } else {
                const auto& P = st.projects[st.curProj - st.gallery.size()];
                std::ostringstream doc;
                doc << "[" << P.level << " PROJECT] " << P.title << "\n"
                    << "FILE: " << P.file << "\n\n"
                    << "GOAL: " << P.goal << "\n"
                    << "CONCEPTS PRACTISED: " << P.requirements << "\n"
                    << "INCREMENTAL TASKS: " << P.tasks << "\n"
                    << "EXPECTED OUTPUT: " << P.expectedOutput;
                SetWindowTextA(st.contentEdit, toCrLf(doc.str()).c_str());
                std::string rel = P.file;
                for (char& c : rel) if (c == '/') c = '\\';
                std::string full = resolveStudioResourceDir("examples\\projects_learning") + "\\" +
                                   rel.substr(rel.find_last_of('\\') + 1);
                std::ifstream pf(full, std::ios::binary);
                std::ostringstream cs;
                if (pf) cs << pf.rdbuf();
                SetWindowTextA(st.codeEdit, toCrLf(cs.str()).c_str());
                SetWindowTextA(st.outEdit, toCrLf("Expected: " + P.expectedOutput).c_str());
            }
        }
    };

    auto layoutStudio = [&](HWND, int w, int h) {
        int uiPt = std::clamp(g_prefs.fontSizePt - 1, 10, 20);
        int sc = std::max(0, uiPt - 12);
        int topH = 44 + sc * 2;
        int navW = 270 + sc * 8;
        int botH = 44 + sc * 2;
        int optH = 34 + sc * 2;
        int pad = 8;

        MoveWindow(st.hdrStat, 0, 0, w, 28 + sc * 2, TRUE);
        int yBar = 32 + sc * 2;
        int bx = pad;
        int bw = 140 + sc * 6;
        MoveWindow(st.btnTabL, bx, yBar, bw, topH - 12, TRUE); bx += bw + 6;
        MoveWindow(st.btnTabE, bx, yBar, bw + 12, topH - 12, TRUE); bx += bw + 18;
        MoveWindow(st.btnTabP, bx, yBar, bw, topH - 12, TRUE);
        MoveWindow(st.btnClose, w - (120 + sc * 4) - pad, yBar, 120 + sc * 4, topH - 12, TRUE);
        MoveWindow(st.btnPace, w - (120 + sc * 4) - (165 + sc * 6) - pad * 2, yBar, 165 + sc * 6, topH - 12, TRUE);

        int yMain = yBar + (topH - 12) + 8;
        int mainH = std::max(180, h - yMain - botH - 10);
        MoveWindow(st.navList, pad, yMain, navW, mainH, TRUE);

        int rx = pad + navW + 10;
        int rw = std::max(240, w - rx - pad);
        bool hasOpts = (st.tab == 1 && !st.exercises.empty() && !st.exercises[st.curEx].choices.empty()) ||
                       (st.tab == 0 && !st.lessons.empty() && st.lessons[st.curLesson].quizChoices.size() >= 4);
        int optsArea = hasOpts ? (optH + 6) : 0;
        int usableH = mainH - optsArea;
        int hDoc = (usableH * 42) / 100;
        int hCode = (usableH * 34) / 100;
        int hOut = std::max(60, usableH - hDoc - hCode - 12);

        MoveWindow(st.contentEdit, rx, yMain, rw, hDoc, TRUE);
        int yCode = yMain + hDoc + 6;
        MoveWindow(st.codeEdit, rx, yCode, rw, hCode, TRUE);
        int yOpt = yCode + hCode + 6;
        if (hasOpts) {
            int ow = (rw - 18) / 4;
            for (int i = 0; i < 4; ++i) {
                MoveWindow(st.optBtns[i], rx + i * (ow + 6), yOpt, ow, optH, TRUE);
            }
            yOpt += optH + 6;
        }
        MoveWindow(st.outEdit, rx, yOpt, rw, hOut, TRUE);

        int yb = h - botH + 4;
        int abw = std::max(90, (w - pad * 8) / 7);
        int bh = botH - 10;
        int ax = pad;
        MoveWindow(st.btnPrev, ax, yb, abw, bh, TRUE); ax += abw + pad;
        MoveWindow(st.btnNext, ax, yb, abw, bh, TRUE); ax += abw + pad;
        MoveWindow(st.btnRun, ax, yb, abw, bh, TRUE); ax += abw + pad;
        MoveWindow(st.btnCheck, ax, yb, abw, bh, TRUE); ax += abw + pad;
        MoveWindow(st.btnHint, ax, yb, abw, bh, TRUE); ax += abw + pad;
        MoveWindow(st.btnAnswer, ax, yb, abw, bh, TRUE); ax += abw + pad;
        MoveWindow(st.btnLoadIde, ax, yb, std::max(abw, w - ax - pad), bh, TRUE);
    };

    WNDCLASSA wc{};
    wc.lpfnWndProc = [](HWND d, UINT m, WPARAM w, LPARAM l) -> LRESULT {
        auto* s = reinterpret_cast<StudioState*>(GetWindowLongPtrA(d, GWLP_USERDATA));
        if (m == WM_CREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTA*>(l);
            SetWindowLongPtrA(d, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return 0;
        }
        if (!s) return DefWindowProcA(d, m, w, l);
        if (m == WM_ERASEBKGND) {
            RECT rc{};
            GetClientRect(d, &rc);
            FillRect(reinterpret_cast<HDC>(w), &rc, s->brBg);
            return 1;
        }
        if (m == WM_CTLCOLORSTATIC || m == WM_CTLCOLOREDIT || m == WM_CTLCOLORLISTBOX) {
            HDC hdc = reinterpret_cast<HDC>(w);
            HWND ctrl = reinterpret_cast<HWND>(l);
            if (ctrl == s->hdrStat) {
                SetTextColor(hdc, g_prefs.highContrast ? RGB(0xff, 0xff, 0x00) : COL_FG_WHITE);
                SetBkColor(hdc, g_prefs.highContrast ? RGB(0x00, 0x00, 0x80) : RGB(0x0b, 0x5d, 0x38));
                return reinterpret_cast<INT_PTR>(s->brHeader);
            }
            SetTextColor(hdc, g_prefs.highContrast ? RGB(0xff, 0xff, 0xff) : COL_FG_TEXT);
            SetBkColor(hdc, g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : RGB(0x1e, 0x1e, 0x1e));
            return reinterpret_cast<INT_PTR>(s->brPanel);
        }
        if (m == WM_DRAWITEM) {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(l);
            if (dis && dis->CtlType == ODT_BUTTON) {
                bool isActive = (dis->CtlID == static_cast<UINT>(LS_TAB_LESSONS) && s->tab == 0) ||
                                (dis->CtlID == static_cast<UINT>(LS_TAB_EXERCISES) && s->tab == 1) ||
                                (dis->CtlID == static_cast<UINT>(LS_TAB_PROJECTS) && s->tab == 2) ||
                                (dis->CtlID >= static_cast<UINT>(LS_OPT_1) && dis->CtlID <= static_cast<UINT>(LS_OPT_4) &&
                                 static_cast<int>(dis->CtlID - LS_OPT_1) == s->selectedOpt);
                COLORREF bg = g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : RGB(0x2d, 0x30, 0x38);
                if (dis->CtlID == static_cast<UINT>(LS_BTN_RUN) || dis->CtlID == static_cast<UINT>(LS_BTN_CHECK) || isActive) {
                    bg = g_prefs.highContrast ? RGB(0x00, 0x40, 0x00) : RGB(0x16, 0x82, 0x5d);
                } else if (dis->CtlID == static_cast<UINT>(LS_BTN_CLOSE)) {
                    bg = g_prefs.highContrast ? RGB(0x80, 0x00, 0x00) : RGB(0x7a, 0x20, 0x20);
                }
                if (dis->itemState & ODS_SELECTED) bg = RGB(0x00, 0x55, 0xaa);
                HBRUSH br = CreateSolidBrush(bg);
                FillRect(dis->hDC, &dis->rcItem, br);
                DeleteObject(br);
                if (g_prefs.highContrast || (dis->itemState & ODS_FOCUS) || isActive) {
                    HBRUSH bbr = CreateSolidBrush((dis->itemState & ODS_FOCUS) ? RGB(0xff, 0xff, 0x00) : RGB(0x4e, 0xc9, 0xb0));
                    FrameRect(dis->hDC, &dis->rcItem, bbr);
                    DeleteObject(bbr);
                }
                SetBkMode(dis->hDC, TRANSPARENT);
                SetTextColor(dis->hDC, RGB(0xff, 0xff, 0xff));
                char txt[160] = "";
                GetWindowTextA(dis->hwndItem, txt, sizeof(txt));
                DrawTextA(dis->hDC, txt, -1, &dis->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                if (dis->itemState & ODS_FOCUS) {
                    RECT frc = dis->rcItem;
                    InflateRect(&frc, -3, -3);
                    DrawFocusRect(dis->hDC, &frc);
                }
                return TRUE;
            }
        }
        if (m == WM_CLOSE) {
            s->open = false;
            DestroyWindow(d);
            return 0;
        }
        return DefWindowProcA(d, m, w, l);
    };
    wc.hInstance = g_hInst;
    wc.lpszClassName = "NaagLearningStudioClass";
    wc.hbrBackground = st.brBg;
    RegisterClassA(&wc);

    RECT prc{};
    GetWindowRect(parentHwnd, &prc);
    EnableWindow(parentHwnd, FALSE);
    HWND dlg = CreateWindowExA(0, "NaagLearningStudioClass",
        "Naag Learning Studio - Seekhna Shuru Karo (Offline)",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        prc.left + 40, prc.top + 30, 1080, 720,
        parentHwnd, nullptr, g_hInst, &st);

    auto mkBtn = [&](int id, const char* txt, const wchar_t* accName) {
        HWND b = CreateWindowExA(0, "BUTTON", txt, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            0, 0, 100, 30, dlg, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_hInst, nullptr);
        SendMessageA(b, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);
        setAccessibleName(b, accName);
        return b;
    };

    st.hdrStat = CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
        0, 0, 800, 28, dlg, reinterpret_cast<HMENU>(static_cast<INT_PTR>(LS_HDR_STAT)), g_hInst, nullptr);
    SendMessageA(st.hdrStat, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);

    st.btnTabL = mkBtn(LS_TAB_LESSONS, "Lessons (30)", L"Lessons Tab");
    st.btnTabE = mkBtn(LS_TAB_EXERCISES, "Practice Exercises", L"Practice Exercises Tab");
    st.btnTabP = mkBtn(LS_TAB_PROJECTS, "Projects & Examples", L"Projects and Examples Tab");
    st.btnPace = mkBtn(LS_BTN_PACE, "Pace: General", L"Change Learner Pace");
    st.btnClose = mkBtn(LS_BTN_CLOSE, "Band Karo", L"Close Learning Studio");

    st.navList = CreateWindowExA(WS_EX_CLIENTEDGE, "LISTBOX", "",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
        0, 0, 260, 400, dlg, reinterpret_cast<HMENU>(static_cast<INT_PTR>(LS_LIST_NAV)), g_hInst, nullptr);
    SendMessageA(st.navList, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
    setAccessibleName(st.navList, L"Lessons and Projects List");

    st.contentEdit = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        0, 0, 600, 220, dlg, reinterpret_cast<HMENU>(static_cast<INT_PTR>(LS_EDIT_CONTENT)), g_hInst, nullptr);
    SendMessageA(st.contentEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
    setAccessibleName(st.contentEdit, L"Lesson Explanation and Instructions");

    st.codeEdit = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN,
        0, 0, 600, 180, dlg, reinterpret_cast<HMENU>(static_cast<INT_PTR>(LS_EDIT_CODE)), g_hInst, nullptr);
    SendMessageA(st.codeEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_codeFont), TRUE);
    setAccessibleName(st.codeEdit, L"Editable Practice Code Area");

    for (int i = 0; i < 4; ++i) {
        st.optBtns[i] = mkBtn(LS_OPT_1 + i, "Option", L"Answer Choice");
        ShowWindow(st.optBtns[i], SW_HIDE);
    }

    st.outEdit = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        0, 0, 600, 120, dlg, reinterpret_cast<HMENU>(static_cast<INT_PTR>(LS_EDIT_OUTPUT)), g_hInst, nullptr);
    SendMessageA(st.outEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_termFont), TRUE);
    setAccessibleName(st.outEdit, L"NVM Output and Feedback");

    st.btnPrev = mkBtn(LS_BTN_PREV, "Pichla", L"Previous Lesson or Item");
    st.btnNext = mkBtn(LS_BTN_NEXT, "Agla", L"Next Lesson or Item");
    st.btnRun = mkBtn(LS_BTN_RUN, "Example Chalao", L"Run Code with NVM");
    st.btnCheck = mkBtn(LS_BTN_CHECK, "Exercise Karo", L"Check Exercise or Mark Complete");
    st.btnHint = mkBtn(LS_BTN_HINT, "Hint Dekho", L"Show Hint");
    st.btnAnswer = mkBtn(LS_BTN_ANSWER, "Answer Dekho", L"Show Solution");
    st.btnLoadIde = mkBtn(LS_BTN_LOAD_IDE, "Load in IDE", L"Load Code into Main Editor");

    populateNav();
    loadActiveItem();
    RECT crc{};
    GetClientRect(dlg, &crc);
    layoutStudio(dlg, crc.right - crc.left, crc.bottom - crc.top);
    SetFocus(st.navList);

    auto getCodeText = [&]() {
        int len = GetWindowTextLengthA(st.codeEdit);
        std::string buf(static_cast<size_t>(len) + 1, '\0');
        GetWindowTextA(st.codeEdit, buf.data(), len + 1);
        buf.resize(static_cast<size_t>(len));
        return buf;
    };

    MSG m;
    while (st.open && IsWindow(dlg) && GetMessageA(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_SIZE && m.hwnd == dlg) {
            layoutStudio(dlg, LOWORD(m.lParam), HIWORD(m.lParam));
        }
        if (m.message == WM_COMMAND && m.hwnd == dlg) {
            int id = LOWORD(m.wParam);
            int code = HIWORD(m.wParam);
            if (id == LS_LIST_NAV && code == LBN_SELCHANGE) {
                LRESULT sel = SendMessageA(st.navList, LB_GETCURSEL, 0, 0);
                if (sel != LB_ERR && static_cast<size_t>(sel) < st.navRows.size()) {
                    const auto& nr = st.navRows[static_cast<size_t>(sel)];
                    if (!nr.isHeader && nr.itemIdx >= 0) {
                        if (nr.kind == 0) st.curLesson = static_cast<size_t>(nr.itemIdx);
                        else if (nr.kind == 1) st.curEx = static_cast<size_t>(nr.itemIdx);
                        else if (nr.kind == 2) st.curProj = static_cast<size_t>(nr.itemIdx);
                        else if (nr.kind == 3) st.curProj = st.gallery.size() + static_cast<size_t>(nr.itemIdx);
                        loadActiveItem();
                        RECT rc2{}; GetClientRect(dlg, &rc2);
                        layoutStudio(dlg, rc2.right - rc2.left, rc2.bottom - rc2.top);
                    }
                }
                continue;
            }
            if (id == LS_TAB_LESSONS || id == LS_TAB_EXERCISES || id == LS_TAB_PROJECTS) {
                st.tab = (id == LS_TAB_LESSONS) ? 0 : ((id == LS_TAB_EXERCISES) ? 1 : 2);
                populateNav();
                loadActiveItem();
                RECT rc2{}; GetClientRect(dlg, &rc2);
                layoutStudio(dlg, rc2.right - rc2.left, rc2.bottom - rc2.top);
                InvalidateRect(dlg, nullptr, TRUE);
                continue;
            }
            if (id == LS_BTN_PACE) {
                int next = (static_cast<int>(g_prefs.learnerPace) + 1) % 3;
                g_prefs.learnerPace = static_cast<naag::studio::LearnerPace>(next);
                if (g_prefs.learnerPace == naag::studio::LearnerPace::Senior && g_prefs.fontSizePt < 15) {
                    g_prefs.fontSizePt = 16;
                }
                naag::studio::saveStudioPrefs(g_prefs);
                applyStudioPreferences(parentHwnd);
                SendMessageA(st.contentEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
                SendMessageA(st.codeEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_codeFont), TRUE);
                SendMessageA(st.outEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_termFont), TRUE);
                SendMessageA(st.navList, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
                loadActiveItem();
                RECT rc2{}; GetClientRect(dlg, &rc2);
                layoutStudio(dlg, rc2.right - rc2.left, rc2.bottom - rc2.top);
                continue;
            }
            if (id == LS_BTN_CLOSE || id == IDCANCEL) {
                st.open = false;
                DestroyWindow(dlg);
                break;
            }
            if (id >= LS_OPT_1 && id <= LS_OPT_4) {
                st.selectedOpt = id - LS_OPT_1;
                for (int i = 0; i < 4; ++i) InvalidateRect(st.optBtns[i], nullptr, FALSE);
                continue;
            }
            if (id == LS_BTN_PREV) {
                if (st.tab == 0 && !st.lessons.empty()) st.curLesson = (st.curLesson + st.lessons.size() - 1) % st.lessons.size();
                else if (st.tab == 1 && !st.exercises.empty()) st.curEx = (st.curEx + st.exercises.size() - 1) % st.exercises.size();
                else if (st.tab == 2 && (st.gallery.size() + st.projects.size()) > 0) {
                    size_t tot = st.gallery.size() + st.projects.size();
                    st.curProj = (st.curProj + tot - 1) % tot;
                }
                populateNav(); loadActiveItem();
                RECT rc2{}; GetClientRect(dlg, &rc2);
                layoutStudio(dlg, rc2.right - rc2.left, rc2.bottom - rc2.top);
                continue;
            }
            if (id == LS_BTN_NEXT) {
                if (st.tab == 0 && !st.lessons.empty()) st.curLesson = (st.curLesson + 1) % st.lessons.size();
                else if (st.tab == 1 && !st.exercises.empty()) st.curEx = (st.curEx + 1) % st.exercises.size();
                else if (st.tab == 2 && (st.gallery.size() + st.projects.size()) > 0) {
                    size_t tot = st.gallery.size() + st.projects.size();
                    st.curProj = (st.curProj + 1) % tot;
                }
                populateNav(); loadActiveItem();
                RECT rc2{}; GetClientRect(dlg, &rc2);
                layoutStudio(dlg, rc2.right - rc2.left, rc2.bottom - rc2.top);
                continue;
            }
            if (id == LS_BTN_RUN) {
                int ec = -1;
                std::string out = runCodeStringWithNvm(getCodeText(), ec);
                std::ostringstream res;
                res << (ec == 0 ? "[NVM Output - Success]\n" : "[NVM Output - Error]\n") << out;
                if (ec != 0) {
                    auto tr = naag::studio::translateDiagnostic(out);
                    res << "\nHinglish Samjhaav: " << (g_hinglishUi ? tr.hinglishMessage : tr.englishMessage);
                } else if (st.tab == 2) {
                    if (st.curProj < st.gallery.size()) g_progress.completedProjects.insert(st.gallery[st.curProj].title);
                    else if (st.curProj - st.gallery.size() < st.projects.size()) g_progress.completedProjects.insert(st.projects[st.curProj - st.gallery.size()].title);
                    naag::studio::saveLearningProgress(g_progress);
                    populateNav(); updateHeader();
                }
                SetWindowTextA(st.outEdit, toCrLf(res.str()).c_str());
                continue;
            }
            if (id == LS_BTN_CHECK) {
                if (st.tab == 0 && !st.lessons.empty()) {
                    const auto& L = st.lessons[st.curLesson];
                    if (st.selectedOpt >= 0 && !L.quizChoices.empty()) {
                        g_progress.totalAttempts++;
                        if (st.selectedOpt == L.quizCorrectIndex) {
                            g_progress.completedLessons.insert(L.number);
                            g_progress.exercisesPassed++;
                            naag::studio::saveLearningProgress(g_progress);
                            populateNav(); updateHeader();
                            SetWindowTextA(st.outEdit, toCrLf("Shabash! Quiz sahi hua aur Lesson complete mark ho gaya!\n\n" + L.quizWhyWrong).c_str());
                        } else {
                            naag::studio::saveLearningProgress(g_progress);
                            SetWindowTextA(st.outEdit, toCrLf("Yeh option sahi nahi hai. Dobara try karo!\nHint: " + L.quizHint + "\n\n" + L.quizWhyWrong).c_str());
                        }
                    } else {
                        g_progress.completedLessons.insert(L.number);
                        naag::studio::saveLearningProgress(g_progress);
                        populateNav(); updateHeader();
                        SetWindowTextA(st.outEdit, toCrLf("Lesson " + std::to_string(L.number) + " complete mark ho gaya!").c_str());
                    }
                } else if (st.tab == 1 && !st.exercises.empty()) {
                    const auto& E = st.exercises[st.curEx];
                    g_progress.totalAttempts++;
                    naag::studio::ExerciseFeedback fb;
                    if (!E.choices.empty()) {
                        fb = naag::studio::evaluateChoiceExercise(E, st.selectedOpt, g_hinglishUi);
                    } else {
                        int ec = -1;
                        std::string out = runCodeStringWithNvm(getCodeText(), ec);
                        fb = naag::studio::evaluateCodeExerciseOutput(E, out, ec, g_hinglishUi);
                        if (ec != 0) fb.message += "\n\n[NVM Error]\n" + out;
                    }
                    if (fb.passed) g_progress.exercisesPassed++;
                    naag::studio::saveLearningProgress(g_progress);
                    updateHeader();
                    SetWindowTextA(st.outEdit, toCrLf(fb.message + (fb.hint.empty() ? "" : ("\nHint: " + fb.hint))).c_str());
                }
                continue;
            }
            if (id == LS_BTN_HINT) {
                std::string h = "Hint: Example ko dhyan se padho aur Example Chalao dabao.";
                if (st.tab == 0 && !st.lessons.empty()) h = "Hint: " + st.lessons[st.curLesson].quizHint + "\nTask: " + st.lessons[st.curLesson].task;
                else if (st.tab == 1 && !st.exercises.empty()) h = "Hint: " + st.exercises[st.curEx].hint;
                SetWindowTextA(st.outEdit, toCrLf(h).c_str());
                continue;
            }
            if (id == LS_BTN_ANSWER) {
                std::string sol;
                if (st.tab == 0 && !st.lessons.empty()) sol = "Task Solution:\n" + st.lessons[st.curLesson].answer;
                else if (st.tab == 1 && !st.exercises.empty()) sol = "Solution:\n" + st.exercises[st.curEx].solution;
                if (!sol.empty()) SetWindowTextA(st.outEdit, toCrLf(sol).c_str());
                continue;
            }
            if (id == LS_BTN_LOAD_IDE) {
                if (g_isModified) {
                    int ans = MessageBoxA(dlg,
                        g_hinglishUi ? "Main Editor mein unsaved changes hain. Kya aap unhe replace karna chahte hain?"
                                     : "You have unsaved changes in the main editor. Replace them?",
                        "Naag Studio", MB_YESNO | MB_ICONQUESTION);
                    if (ans != IDYES) continue;
                }
                std::string codeToLoad = getCodeText();
                newFile();
                SetWindowTextA(g_editor, toCrLf(codeToLoad).c_str());
                applySyntaxHighlighting();
                g_isModified = true;
                updateStatusAndTitle();
                st.open = false;
                DestroyWindow(dlg);
                break;
            }
        }
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) {
            st.open = false;
            DestroyWindow(dlg);
            break;
        }
        bool inCode = (GetFocus() == st.codeEdit);
        if (inCode && m.message == WM_KEYDOWN && m.wParam == VK_TAB && (GetKeyState(VK_CONTROL) & 0x8000)) {
            HWND nxt = GetNextDlgTabItem(dlg, st.codeEdit, (GetKeyState(VK_SHIFT) & 0x8000) ? TRUE : FALSE);
            if (nxt) SetFocus(nxt);
            continue;
        }
        if (inCode || !IsDialogMessageA(dlg, &m)) {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }

    if (IsWindow(dlg)) DestroyWindow(dlg);
    DeleteObject(st.brBg);
    DeleteObject(st.brPanel);
    DeleteObject(st.brHeader);
    EnableWindow(parentHwnd, TRUE);
    SetForegroundWindow(parentHwnd);
}

void showExerciseEngine(HWND hwnd) {
    showLearningStudio(hwnd, 1);
}

void showProjectPacks(HWND hwnd) {
    showLearningStudio(hwnd, 2);
}

void showLearningCenter(HWND hwnd) {
    showLearningStudio(hwnd, 0);
}

void showExampleGallery(HWND hwnd) {
    showLearningStudio(hwnd, 2);
}

void showStepVisualizer(HWND hwnd) {
    if (g_isModified || g_currentFile.empty()) {
        if (!saveCurrentFile(false)) return;
    }
    if (!g_dapRunning.load()) {
        startOrContinueDebug();
    }
    while (true) {
        int r = MessageBoxA(hwnd,
            "Step-by-Step Execution Visualizer (Real NVM + DAP)\n\n"
            "Output panel mein current line, variables aur output dekho.\n\n"
            "[YES] Agla Step (Next)  |  [NO] Variables & Line Dekho  |  [CANCEL] Band Karo",
            "Naag Execution Visualizer", MB_YESNOCANCEL | MB_ICONINFORMATION);
        if (r == IDYES && g_dapRunning.load()) {
            sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"next\"}");
            sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"stackTrace\",\"arguments\":{\"threadId\":1}}");
            sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"variables\",\"arguments\":{\"variablesReference\":2}}");
        } else if (r == IDNO && g_dapRunning.load()) {
            sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"stackTrace\",\"arguments\":{\"threadId\":1}}");
            sendDapJson("{\"seq\":" + std::to_string(g_dapSeq++) + ",\"type\":\"request\",\"command\":\"variables\",\"arguments\":{\"variablesReference\":2}}");
        } else {
            stopDapSession();
            break;
        }
    }
}

void showBeginnerHomeScreen(HWND hwnd) {
    struct HomeDlgState {
        int choice = 0;
        HWND parent = nullptr;
    } st{0, hwnd};

    WNDCLASSA wc{};
    wc.lpfnWndProc = [](HWND d, UINT m, WPARAM w, LPARAM l) -> LRESULT {
        auto* s = reinterpret_cast<HomeDlgState*>(GetWindowLongPtrA(d, GWLP_USERDATA));
        if (m == WM_CREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTA*>(l);
            SetWindowLongPtrA(d, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return 0;
        }
        if (m == WM_COMMAND && s) {
            int id = LOWORD(w);
            if (id >= 9001 && id <= 9008) {
                s->choice = id;
                DestroyWindow(d);
                return 0;
            }
            if (id == IDCANCEL) {
                s->choice = 0;
                DestroyWindow(d);
                return 0;
            }
        }
        if (m == WM_CTLCOLORSTATIC && g_prefs.highContrast) {
            HDC hdc = reinterpret_cast<HDC>(w);
            SetTextColor(hdc, RGB(0xff, 0xff, 0xff));
            SetBkColor(hdc, RGB(0x00, 0x00, 0x00));
            return reinterpret_cast<INT_PTR>(GetStockObject(BLACK_BRUSH));
        }
        if (m == WM_ERASEBKGND && g_prefs.highContrast) {
            RECT rc{};
            GetClientRect(d, &rc);
            FillRect(reinterpret_cast<HDC>(w), &rc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            return 1;
        }
        if (m == WM_CLOSE) {
            DestroyWindow(d);
            return 0;
        }
        return DefWindowProcA(d, m, w, l);
    };
    wc.hInstance = g_hInst;
    wc.lpszClassName = "NaagBeginnerHomeClass";
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassA(&wc);

    int uiPt = std::clamp(g_prefs.fontSizePt - 1, 10, 20);
    int scale = std::max(0, uiPt - 12);
    int dlgW = 540 + scale * 22;
    int hdrH = 28 + scale * 2;
    int subH = 26 + scale * 2;
    int btnW = (dlgW - 64) / 2;
    int btnH = 48 + scale * 3;
    int subBtnH = 40 + scale * 3;
    int y0 = 18;
    int ySub = y0 + hdrH + 4;
    int yRow1 = ySub + subH + 10;
    int yRow2 = yRow1 + btnH + 12;
    int yRow3 = yRow2 + btnH + 12;
    int yRow4 = yRow3 + btnH + 16;
    int dlgH = yRow4 + subBtnH + 56;

    EnableWindow(hwnd, FALSE);
    HWND dlg = CreateWindowExA(WS_EX_DLGMODALFRAME, "NaagBeginnerHomeClass",
        g_hinglishUi ? "Naag Studio - Beginner Home" : "Naag Studio - Welcome",
        WS_POPUP | WS_CAPTION | WS_SYSMENU,
        CW_USEDEFAULT, CW_USEDEFAULT, dlgW, dlgH, hwnd, nullptr, g_hInst, &st);

    HWND firstBtn = nullptr;
    auto mkBtn = [&](int id, const char* txt, int x, int y, int bw, int bh) {
        HWND b = CreateWindowExA(0, "BUTTON", txt, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            x, y, bw, bh, dlg, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_hInst, nullptr);
        SendMessageA(b, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);
        if (!firstBtn) firstBtn = b;
    };

    HWND hdr = CreateWindowExA(0, "STATIC",
        g_hinglishUi ? "Namaste! Naag Studio mein aapka swagat hai." : "Namaste! Welcome to Naag Studio.",
        WS_CHILD | WS_VISIBLE, 24, y0, dlgW - 48, hdrH, dlg, nullptr, g_hInst, nullptr);
    SendMessageA(hdr, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiBoldFont), TRUE);

    HWND sub = CreateWindowExA(0, "STATIC",
        g_hinglishUi ? "Neeche se apna pehla kadam chunein (Keyboard Tab / Enter bhi chalega):" : "Choose an action below (Tab / Enter / Esc supported):",
        WS_CHILD | WS_VISIBLE, 24, ySub, dlgW - 48, subH, dlg, nullptr, g_hInst, nullptr);
    SendMessageA(sub, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);

    int col2 = 24 + btnW + 16;
    mkBtn(9001, g_hinglishUi ? "1. Naya Program" : "1. New Program", 24, yRow1, btnW, btnH);
    mkBtn(9002, g_hinglishUi ? "2. Program Chalao" : "2. Run Program", col2, yRow1, btnW, btnH);
    mkBtn(9003, g_hinglishUi ? "3. Seekhna Shuru Karo (30)" : "3. Learning Center (30)", 24, yRow2, btnW, btnH);
    mkBtn(9004, g_hinglishUi ? "4. Examples & Projects" : "4. Examples & Projects", col2, yRow2, btnW, btnH);
    mkBtn(9005, g_hinglishUi ? "5. Apna Project Kholo" : "5. Open My Program", 24, yRow3, btnW, btnH);
    mkBtn(9006, g_hinglishUi ? "6. Practice Exercises" : "6. Practice Exercises", col2, yRow3, btnW, btnH);
    mkBtn(9007, g_hinglishUi ? "Bhasha: Hinglish / English" : "Language: English / Hinglish", 24, yRow4, btnW, subBtnH);
    mkBtn(9008, g_prefs.beginnerMode ? "Advanced Mode Mein Jao" : "Beginner Mode Mein Jao", col2, yRow4, btnW, subBtnH);

    RECT prc{};
    GetWindowRect(hwnd, &prc);
    SetWindowPos(dlg, nullptr, prc.left + 160, prc.top + 80, dlgW, dlgH, SWP_NOZORDER);
    ShowWindow(dlg, SW_SHOW);
    if (firstBtn) SetFocus(firstBtn);

    MSG m;
    while (IsWindow(dlg) && GetMessageA(&m, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageA(dlg, &m)) {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
    EnableWindow(hwnd, TRUE);
    SetForegroundWindow(hwnd);

    if (st.choice == 9001) guidedNewProgram(hwnd);
    else if (st.choice == 9002) runNvmInTerminal(false);
    else if (st.choice == 9003) showLearningCenter(hwnd);
    else if (st.choice == 9004) showExampleGallery(hwnd);
    else if (st.choice == 9005) openFileDialog();
    else if (st.choice == 9006) showExerciseEngine(hwnd);
    else if (st.choice == 9007) { g_prefs.hinglishUi = !g_prefs.hinglishUi; naag::studio::saveStudioPrefs(g_prefs); applyStudioPreferences(hwnd); }
    else if (st.choice == 9008) { g_prefs.beginnerMode = !g_prefs.beginnerMode; naag::studio::saveStudioPrefs(g_prefs); applyStudioPreferences(hwnd); }
}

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
    AppendMenuA(hRun, MF_STRING, IDM_VIEW_EXPLAIN_LINE, g_hinglishUi ? "Code Samjho (Line Explain)" : "Explain Current Line");
    AppendMenuA(hRun, MF_STRING, IDM_VIEW_STEP_VIS, g_hinglishUi ? "Step-by-Step Chalao (Visualizer)" : "Step Execution Visualizer");
    AppendMenuA(hRun, MF_STRING, IDM_RUN_CHECK, g_hinglishUi ? "Galtiyan Check Karo\tF7" : "Check Syntax\tF7");
    if (!g_prefs.beginnerMode) {
        AppendMenuA(hRun, MF_STRING, IDM_RUN_COMPILE, g_hinglishUi ? "Bytecode Banao (.ngc)\tCtrl+B" : "Compile to .ngc\tCtrl+B");
    }
    AppendMenuA(hRun, MF_STRING, IDM_RUN_STOP, g_hinglishUi ? "Program Roko\tShift+F5" : "Stop Execution\tShift+F5");
    AppendMenuA(hRun, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hRun, MF_STRING, IDM_TERM_COPY, g_hinglishUi ? "Output Copy Karo" : "Copy Output");
    AppendMenuA(hRun, MF_STRING, IDM_RUN_CLEAR, g_hinglishUi ? "Output Saaf Karo" : "Clear Terminal");
    AppendMenuA(hBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hRun), g_hinglishUi ? "&Chalao" : "&Run");

    if (!g_prefs.beginnerMode) {
        HMENU hDbg = CreatePopupMenu();
        AppendMenuA(hDbg, MF_STRING, IDM_DBG_START_CONT, g_hinglishUi ? "Debug Karo / Aage Badho\tF6" : "Start / Continue Debugging\tF6");
        AppendMenuA(hDbg, MF_STRING, IDM_DBG_TOGGLE_BP, g_hinglishUi ? "Breakpoint Lagao/Hatao\tF9" : "Toggle Breakpoint\tF9");
        AppendMenuA(hDbg, MF_STRING, IDM_DBG_STEP_OVER, "Step Over\tF10");
        AppendMenuA(hDbg, MF_STRING, IDM_DBG_STEP_INTO, "Step Into\tF11");
        AppendMenuA(hDbg, MF_STRING, IDM_DBG_STOP, g_hinglishUi ? "Debug Roko\tShift+F6" : "Stop Debugging\tShift+F6");
        AppendMenuA(hBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hDbg), g_hinglishUi ? "&Debug Karo" : "&Debug");
    }

    HMENU hHelp = CreatePopupMenu();
    AppendMenuA(hHelp, MF_STRING, IDM_VIEW_HOME, g_hinglishUi ? "Beginner Home Screen" : "Beginner Home");
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_DOCS, g_hinglishUi ? "Seekhna Shuru Karo (30 Lessons)" : "Learning Center (30 Lessons)");
    AppendMenuA(hHelp, MF_STRING, IDM_VIEW_EXERCISES, g_hinglishUi ? "Practice Exercises (Quiz & Code)" : "Practice Exercises");
    AppendMenuA(hHelp, MF_STRING, IDM_VIEW_GALLERY, g_hinglishUi ? "Examples Dekho (11 Beginner)" : "Example Gallery (11 Beginner)");
    AppendMenuA(hHelp, MF_STRING, IDM_VIEW_PROJECTS, g_hinglishUi ? "Learning Projects (10 Intermediate/Adv)" : "Learning Projects (10 Intermediate/Adv)");
    const char* paceName = (g_prefs.learnerPace == naag::studio::LearnerPace::Young) ? "Young" :
                           (g_prefs.learnerPace == naag::studio::LearnerPace::Senior ? "Adult/Senior" : "General");
    AppendMenuA(hHelp, MF_STRING, IDM_VIEW_PACE_CYCLE, (std::string("Learner Pace: ") + paceName).c_str());
    AppendMenuA(hHelp, MF_STRING, IDM_VIEW_PROG_EXPORT, g_hinglishUi ? "Progress Export Karo" : "Export Learning Progress");
    AppendMenuA(hHelp, MF_STRING, IDM_VIEW_PROG_RESET, g_hinglishUi ? "Progress Reset Karo" : "Reset Learning Progress");
    AppendMenuA(hHelp, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hHelp, MF_STRING, IDM_MODE_TOGGLE, g_prefs.beginnerMode ? "Switch to Advanced Mode" : "Beginner Mode Mein Jao");
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_LANG_TOGGLE, g_hinglishUi ? "Interface Language: English" : "Interface Language: Hinglish (Default)");
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_TECH_ERR, g_showTechErr ? "[x] Technical error bhi dekho" : "[ ] Technical error bhi dekho");
    AppendMenuA(hHelp, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hHelp, MF_STRING, IDM_VIEW_FONT_INC, g_hinglishUi ? "Font Bada Karo (A+)" : "Increase Font Size");
    AppendMenuA(hHelp, MF_STRING, IDM_VIEW_FONT_DEC, g_hinglishUi ? "Font Chhota Karo (A-)" : "Decrease Font Size");
    AppendMenuA(hHelp, MF_STRING, IDM_VIEW_HIGH_CONTRAST, g_prefs.highContrast ? "[x] High-Contrast Mode" : "[ ] High-Contrast Mode");
    AppendMenuA(hHelp, MF_STRING, IDM_VIEW_REDUCED_MOTION, g_prefs.reducedMotion ? "[x] Reduced Motion" : "[ ] Reduced Motion");
    AppendMenuA(hHelp, MF_STRING, IDM_VIEW_RESET_PREFS, g_hinglishUi ? "Settings Reset Karo" : "Reset to Defaults");
    AppendMenuA(hHelp, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_ABOUT, "About Naag Studio 2.0");
    AppendMenuA(hBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hHelp), g_hinglishUi ? "&Seekho / Madad" : "&Help");

    return hBar;
}

void layoutWindow(int w, int h) {
    int uiPt = std::clamp(g_prefs.fontSizePt - 1, 10, 20);
    int scale = std::max(0, uiPt - 12);
    const int sidebarW = g_prefs.beginnerMode ? 0 : (220 + scale * 6);
    const int toolbarH = 38 + scale * 2;
    const int statusH = 24 + scale * 2;
    const int termTotalH = 185 + scale * 3;
    const int termHdrH = 24 + scale * 2;
    const int sideHdrH = 28 + scale * 2;
    const int gutterW = 48 + scale * 2;

    int contentH = h - statusH;
    if (contentH < 120) contentH = 120;

    int rightX = sidebarW;
    int rightW = (w > sidebarW) ? (w - sidebarW) : 0;
    int editorH = contentH - toolbarH - termTotalH;
    if (editorH < 80) editorH = 80;
    int termY = toolbarH + editorH;

    if (g_sidebarHdr) MoveWindow(g_sidebarHdr, 0, 0, sidebarW, sideHdrH, TRUE);
    if (g_sidebarList) MoveWindow(g_sidebarList, 0, sideHdrH, sidebarW, contentH - sideHdrH, TRUE);

    int btnRunW = (g_prefs.beginnerMode ? 132 : 92) + scale * 8;
    int btnChkW = (g_prefs.beginnerMode ? 116 : 82) + scale * 6;
    int btnCmpW = g_prefs.beginnerMode ? 0 : (96 + scale * 6);
    int btnStpW = 68 + scale * 4;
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
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                0, 28, 220, 400, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SIDEBAR_LIST)), g_hInst, nullptr);
            SendMessageA(g_sidebarList, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);

            g_tabBar = CreateWindowExA(
                0, "NaagTabBarClass", "",
                WS_CHILD | WS_VISIBLE,
                220, 0, 340, 38, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TAB_BAR)), g_hInst, nullptr);

            g_btnRun = CreateWindowExA(
                0, "BUTTON", "> Chalao (F5)",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                560, 5, 92, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_RUN)), g_hInst, nullptr);
            g_btnCheck = CreateWindowExA(
                0, "BUTTON", "Samjho (F7)",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                657, 5, 82, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_CHECK)), g_hInst, nullptr);
            g_btnCompile = CreateWindowExA(
                0, "BUTTON", "Build .ngc",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                744, 5, 96, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_COMPILE)), g_hInst, nullptr);
            g_btnStop = CreateWindowExA(
                0, "BUTTON", "Stop",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                845, 5, 68, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_STOP)), g_hInst, nullptr);

            g_gutter = CreateWindowExA(
                0, "NaagGutterClass", "",
                WS_CHILD | WS_VISIBLE,
                220, 38, 48, 360, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_GUTTER)), g_hInst, nullptr);

            const char* richClass = g_hRichEdit ? "RICHEDIT50W" : "EDIT";
            g_editor = CreateWindowExA(
                0, richClass, "",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL |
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
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL |
                    ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_READONLY,
                220, 424, 600, 156, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TERM_EDIT)), g_hInst, nullptr);
            SendMessageA(g_termEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_termFont), TRUE);
            SendMessageA(g_termEdit, EM_SETLIMITTEXT, 0, 0);

            g_statusBar = CreateWindowExA(
                0, "STATIC", "  Naag (.ng)  |  Ln: 1, Col: 1  |  NVM v1.0.0 Ready",
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                0, 580, 820, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_STATUS_BAR)), g_hInst, nullptr);
            SendMessageA(g_statusBar, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);

            setAccessibleName(g_editor, L"Naag Code Editor");
            setAccessibleName(g_termEdit, L"Program Output and Errors");
            setAccessibleName(g_sidebarList, L"Project Files Explorer");
            setAccessibleName(g_btnRun, L"Program Chalao Run Button");
            setAccessibleName(g_btnCheck, L"Code Samjho Explain or Check Button");
            setAccessibleName(g_btnCompile, L"Compile Bytecode Button");
            setAccessibleName(g_btnStop, L"Stop Program Button");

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
                COLORREF bg = g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : COL_BG_BTN_CMP;
                if (dis->CtlID == IDC_BTN_RUN) bg = g_prefs.highContrast ? RGB(0x00, 0x40, 0x00) : COL_BG_BTN_RUN;
                else if (dis->CtlID == IDC_BTN_STOP) bg = g_prefs.highContrast ? RGB(0x80, 0x00, 0x00) : COL_BG_BTN_STOP;
                if (dis->itemState & ODS_SELECTED) bg = g_prefs.highContrast ? RGB(0x00, 0x00, 0x80) : RGB(0x28, 0x2a, 0x2e);
                HBRUSH br = CreateSolidBrush(bg);
                FillRect(dis->hDC, &dis->rcItem, br);
                DeleteObject(br);
                if (g_prefs.highContrast || (dis->itemState & ODS_FOCUS)) {
                    COLORREF borderCol = (dis->itemState & ODS_FOCUS) ? RGB(0xff, 0xff, 0x00) : RGB(0xff, 0xff, 0xff);
                    HBRUSH bbr = CreateSolidBrush(borderCol);
                    FrameRect(dis->hDC, &dis->rcItem, bbr);
                    DeleteObject(bbr);
                }
                SetBkMode(dis->hDC, TRANSPARENT);
                SetTextColor(dis->hDC, g_prefs.highContrast ? RGB(0xff, 0xff, 0xff) : COL_FG_WHITE);
                char txt[64] = "";
                GetWindowTextA(dis->hwndItem, txt, sizeof(txt));
                DrawTextA(dis->hDC, txt, -1, &dis->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                if (dis->itemState & ODS_FOCUS) {
                    RECT frc = dis->rcItem;
                    InflateRect(&frc, -3, -3);
                    DrawFocusRect(dis->hDC, &frc);
                }
                return TRUE;
            }
            break;
        }
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, g_prefs.highContrast ? RGB(0xff, 0xff, 0xff) : COL_FG_TEXT);
            SetBkColor(hdc, g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : COL_BG_SIDEBAR);
            return reinterpret_cast<INT_PTR>(g_brSidebar);
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            HWND ctrl = reinterpret_cast<HWND>(lParam);
            if (ctrl == g_statusBar) {
                SetTextColor(hdc, g_prefs.highContrast ? RGB(0xff, 0xff, 0x00) : COL_FG_WHITE);
                SetBkColor(hdc, g_prefs.highContrast ? RGB(0x00, 0x00, 0x80) : COL_BG_STATUS);
                return reinterpret_cast<INT_PTR>(g_brStatus);
            }
            if (ctrl == g_termEdit || ctrl == g_termHdr) {
                SetTextColor(hdc, (ctrl == g_termHdr)
                    ? (g_prefs.highContrast ? RGB(0x00, 0xff, 0xff) : COL_FG_MUTED)
                    : (g_prefs.highContrast ? RGB(0xff, 0xff, 0xff) : COL_FG_TEXT));
                SetBkColor(hdc, g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : COL_BG_TERMINAL);
                return reinterpret_cast<INT_PTR>(g_brTerminal);
            }
            if (ctrl == g_sidebarHdr) {
                SetTextColor(hdc, g_prefs.highContrast ? RGB(0x00, 0xff, 0xff) : COL_FG_MUTED);
                SetBkColor(hdc, g_prefs.highContrast ? RGB(0x00, 0x00, 0x00) : COL_BG_SIDEBAR);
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
            if (chunk) {
                g_lastRunOutput += *chunk;
                appendTerminalText(*chunk);
                delete chunk;
            }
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
            unsigned long ec = static_cast<unsigned long>(wParam);
            if (ec == 0) {
                appendTerminalText(g_hinglishUi ? "\n[OK] Program safalta se chal gaya!\n" : "\n[OK] Program finished successfully!\n");
            } else {
                appendTerminalText(g_hinglishUi ? "\n[Galti] Program mein ek galti mili:\n" : "\n[Error] Program encountered an error:\n");
                auto tr = naag::studio::translateDiagnostic(g_lastRunOutput);
                appendTerminalText("  -> " + (g_hinglishUi ? tr.hinglishMessage : tr.englishMessage) + "\n");
                if (!tr.suggestion.empty()) appendTerminalText("  -> Sujhaav: " + tr.suggestion + "\n");
                if (g_showTechErr && !tr.technicalRaw.empty()) {
                    appendTerminalText("  [Technical]: " + tr.technicalRaw + "\n");
                }
            }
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
                case IDM_FILE_NEW:
                    if (g_prefs.beginnerMode) guidedNewProgram(hwnd);
                    else newFile();
                    return 0;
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
                    if (g_prefs.beginnerMode) showCodeExplanation(hwnd);
                    else runDiagnosticsCheck();
                    return 0;
                case IDM_RUN_CHECK: runDiagnosticsCheck(); return 0;
                case IDM_VIEW_EXPLAIN_LINE: showCodeExplanation(hwnd); return 0;
                case IDM_VIEW_STEP_VIS: showStepVisualizer(hwnd); return 0;
                case IDM_TERM_COPY: copyTerminalOutput(hwnd); return 0;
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
                case IDM_HELP_DOCS:
                    if (g_prefs.beginnerMode) showLearningCenter(hwnd);
                    else openDocumentation();
                    return 0;
                case IDM_VIEW_HOME: showBeginnerHomeScreen(hwnd); return 0;
                case IDM_VIEW_EXERCISES: showExerciseEngine(hwnd); return 0;
                case IDM_VIEW_PROJECTS: showProjectPacks(hwnd); return 0;
                case IDM_VIEW_GALLERY: showExampleGallery(hwnd); return 0;
                case IDM_VIEW_PACE_CYCLE: {
                    int next = (static_cast<int>(g_prefs.learnerPace) + 1) % 3;
                    g_prefs.learnerPace = static_cast<naag::studio::LearnerPace>(next);
                    if (g_prefs.learnerPace == naag::studio::LearnerPace::Senior && g_prefs.fontSizePt < 15) {
                        g_prefs.fontSizePt = 16;
                    }
                    naag::studio::saveStudioPrefs(g_prefs);
                    applyStudioPreferences(hwnd);
                    return 0;
                }
                case IDM_VIEW_PROG_EXPORT: {
                    std::string outP = (g_prefs.lastProjectDir.empty() ? naag::studio::getDefaultUserProgramsDir() : g_prefs.lastProjectDir) + "\\naag_progress_report.txt";
                    if (naag::studio::exportLearningProgress(g_progress, outP)) {
                        MessageBoxA(hwnd, ("Progress saved to:\n" + outP).c_str(), "Export Progress", MB_OK | MB_ICONINFORMATION);
                    }
                    return 0;
                }
                case IDM_VIEW_PROG_RESET:
                    g_progress = naag::studio::resetLearningProgress();
                    MessageBoxA(hwnd, g_hinglishUi ? "Learning progress reset ho gaya." : "Learning progress reset.", "Progress Reset", MB_OK | MB_ICONINFORMATION);
                    return 0;
                case IDM_MODE_TOGGLE:
                    g_prefs.beginnerMode = !g_prefs.beginnerMode;
                    naag::studio::saveStudioPrefs(g_prefs);
                    applyStudioPreferences(hwnd);
                    return 0;
                case IDM_HELP_TECH_ERR:
                    g_showTechErr = !g_showTechErr;
                    applyStudioPreferences(hwnd);
                    return 0;
                case IDM_VIEW_FONT_INC:
                    if (g_prefs.fontSizePt < 24) { g_prefs.fontSizePt = std::min(24, g_prefs.fontSizePt + 2); naag::studio::saveStudioPrefs(g_prefs); applyStudioPreferences(hwnd); }
                    return 0;
                case IDM_VIEW_FONT_DEC:
                    if (g_prefs.fontSizePt > 9) { g_prefs.fontSizePt = std::max(9, g_prefs.fontSizePt - 2); naag::studio::saveStudioPrefs(g_prefs); applyStudioPreferences(hwnd); }
                    return 0;
                case IDM_VIEW_HIGH_CONTRAST:
                    g_prefs.highContrast = !g_prefs.highContrast;
                    naag::studio::saveStudioPrefs(g_prefs);
                    applyStudioPreferences(hwnd);
                    return 0;
                case IDM_VIEW_REDUCED_MOTION:
                    g_prefs.reducedMotion = !g_prefs.reducedMotion;
                    naag::studio::saveStudioPrefs(g_prefs);
                    applyStudioPreferences(hwnd);
                    return 0;
                case IDM_VIEW_RESET_PREFS:
                    g_prefs = naag::studio::resetStudioPrefs();
                    applyStudioPreferences(hwnd);
                    return 0;
                case IDM_HELP_EX_MARIO: loadBuiltInExample("06_mario_game.ng"); return 0;
                case IDM_HELP_EX_WEB: loadBuiltInExample("04_csv_and_web.ng"); return 0;
                case IDM_HELP_LANG_TOGGLE: {
                    g_prefs.hinglishUi = !g_prefs.hinglishUi;
                    naag::studio::saveStudioPrefs(g_prefs);
                    applyStudioPreferences(hwnd);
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
            naag::studio::saveStudioPrefs(g_prefs);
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
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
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

    HICON hAppIcon = static_cast<HICON>(LoadImageA(
        hInstance, MAKEINTRESOURCEA(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    HICON hAppIconSm = static_cast<HICON>(LoadImageA(
        hInstance, MAKEINTRESOURCEA(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    if (!hAppIcon) hAppIcon = LoadIconA(nullptr, IDI_APPLICATION);
    if (!hAppIconSm) hAppIconSm = hAppIcon;

    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = "NaagStudioMainClass";
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.hIcon = hAppIcon;
    wc.hIconSm = hAppIconSm;
    wc.hbrBackground = g_brEditorBg;
    RegisterClassExA(&wc);

    g_prefs = naag::studio::loadStudioPrefs();
    g_progress = naag::studio::loadLearningProgress();
    g_hinglishUi = g_prefs.hinglishUi;

    HWND hwnd = CreateWindowExA(
        0, "NaagStudioMainClass", "Naag Studio 2.0 - Official Naag IDE (NVM v1.0.0)",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1200, 760,
        nullptr, createStudioMenu(), hInstance, nullptr);
    if (!hwnd) return 1;
    SendMessageA(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hAppIcon));
    SendMessageA(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hAppIconSm));

    applyStudioPreferences(hwnd);
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    if (lpCmdLine && lpCmdLine[0] != '\0') {
        std::string arg = stripQuotes(lpCmdLine);
        if (!arg.empty() && fileExists(arg)) loadFileIntoEditor(arg);
        else newFile();
    } else {
        std::string defaultEx = resolveStudioResourceDir("examples\\beginner_gallery") + "\\01_hello_world.ng";
        if (fileExists(defaultEx)) loadFileIntoEditor(defaultEx);
        else newFile();
        if (g_prefs.beginnerMode && !std::getenv("NAAG_NO_HOME_MODAL")) {
            PostMessageA(hwnd, WM_COMMAND, IDM_VIEW_HOME, 0);
        }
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
            HWND foc = GetFocus();
            bool inEditor = (foc == g_editor);
            if (inEditor || !IsDialogMessageA(hwnd, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }
        }
    }

    if (hAccel) DestroyAcceleratorTable(hAccel);
    CoUninitialize();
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
