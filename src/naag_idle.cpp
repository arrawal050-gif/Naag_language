#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int IDM_FILE_NEW      = 1001;
constexpr int IDM_FILE_OPEN     = 1002;
constexpr int IDM_FILE_SAVE     = 1003;
constexpr int IDM_FILE_SAVEAS   = 1004;
constexpr int IDM_FILE_EXIT     = 1005;

constexpr int IDM_EDIT_UNDO     = 2001;
constexpr int IDM_EDIT_CUT      = 2002;
constexpr int IDM_EDIT_COPY     = 2003;
constexpr int IDM_EDIT_PASTE    = 2004;
constexpr int IDM_EDIT_SELALL   = 2005;

constexpr int IDM_SHELL_RESTART = 3001;
constexpr int IDM_SHELL_CLEAR   = 3002;

constexpr int IDM_RUN_MODULE    = 4001;
constexpr int IDM_RUN_COMPILE   = 4002;

constexpr int IDM_HELP_MANUALS  = 5001;
constexpr int IDM_HELP_ABOUT    = 5002;

constexpr int IDC_EDIT_MAIN     = 6001;
constexpr int IDC_STATUS_BAR    = 6002;

constexpr UINT WM_APP_APPEND_OUTPUT = WM_APP + 1;
constexpr UINT WM_APP_PROC_ENDED    = WM_APP + 2;

HINSTANCE g_hInst = nullptr;
HFONT g_monoFont = nullptr;
HFONT g_uiFont = nullptr;
HWND g_shellWnd = nullptr;
HWND g_shellEdit = nullptr;
HWND g_shellStatus = nullptr;

std::string g_exeDir;
std::string g_nvmPath;

// Shell child process state
HANDLE g_childProcess = nullptr;
HANDLE g_childStdinWrite = nullptr;
HANDLE g_childStdoutRead = nullptr;
std::atomic<bool> g_shellRunning{false};
int g_inputStartPos = 0;
WNDPROC g_origShellEditProc = nullptr;
WNDPROC g_origEditorEditProc = nullptr;

struct EditorState {
    HWND hwnd = nullptr;
    HWND edit = nullptr;
    HWND status = nullptr;
    std::string filePath;
    bool isModified = false;
};

std::vector<EditorState*> g_editors;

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

std::string toLf(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c != '\r') out.push_back(c);
    }
    return out;
}

std::string getWindowTextStr(HWND hwnd) {
    int len = GetWindowTextLengthA(hwnd);
    if (len <= 0) return "";
    std::string buf(static_cast<size_t>(len) + 1, '\0');
    GetWindowTextA(hwnd, &buf[0], len + 1);
    buf.resize(static_cast<size_t>(len));
    return buf;
}

void appendShellText(const std::string& rawText) {
    if (!g_shellEdit) return;
    std::string text = toCrLf(rawText);
    int len = GetWindowTextLengthA(g_shellEdit);
    SendMessageA(g_shellEdit, EM_SETSEL, static_cast<WPARAM>(len), static_cast<LPARAM>(len));
    SendMessageA(g_shellEdit, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));
    int newLen = GetWindowTextLengthA(g_shellEdit);
    g_inputStartPos = newLen;
    SendMessageA(g_shellEdit, EM_SETSEL, static_cast<WPARAM>(newLen), static_cast<LPARAM>(newLen));
    SendMessageA(g_shellEdit, EM_SCROLLCARET, 0, 0);
}

void stopShellProcess() {
    g_shellRunning = false;
    if (g_childStdinWrite) {
        CloseHandle(g_childStdinWrite);
        g_childStdinWrite = nullptr;
    }
    if (g_childStdoutRead) {
        CloseHandle(g_childStdoutRead);
        g_childStdoutRead = nullptr;
    }
    if (g_childProcess) {
        TerminateProcess(g_childProcess, 0);
        WaitForSingleObject(g_childProcess, 500);
        CloseHandle(g_childProcess);
        g_childProcess = nullptr;
    }
}

void startShellProcess(bool showRestartBanner) {
    stopShellProcess();
    if (showRestartBanner) {
        appendShellText("\n================ RESTART: Shell ================\n");
    }

    if (!fileExists(g_nvmPath)) {
        appendShellText("[Error] nvm.exe not found at: " + g_nvmPath + "\n");
        return;
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE stdinRead = nullptr, stdinWrite = nullptr;
    HANDLE stdoutRead = nullptr, stdoutWrite = nullptr;
    if (!CreatePipe(&stdinRead, &stdinWrite, &sa, 0) ||
        !CreatePipe(&stdoutRead, &stdoutWrite, &sa, 0)) {
        appendShellText("[Error] Failed to create pipes for nvm.exe\n");
        return;
    }
    SetHandleInformation(stdinWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stdoutRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = stdinRead;
    si.hStdOutput = stdoutWrite;
    si.hStdError = stdoutWrite;

    PROCESS_INFORMATION pi{};
    std::string cmd = "\"" + g_nvmPath + "\"";
    std::vector<char> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back('\0');

    BOOL ok = CreateProcessA(
        nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, g_exeDir.c_str(), &si, &pi);

    CloseHandle(stdinRead);
    CloseHandle(stdoutWrite);

    if (!ok) {
        CloseHandle(stdinWrite);
        CloseHandle(stdoutRead);
        appendShellText("[Error] Could not launch nvm.exe\n");
        return;
    }

    CloseHandle(pi.hThread);
    g_childProcess = pi.hProcess;
    g_childStdinWrite = stdinWrite;
    g_childStdoutRead = stdoutRead;
    g_shellRunning = true;

    std::thread([stdoutRead]() {
        char buf[2048];
        DWORD bytesRead = 0;
        while (g_shellRunning && ReadFile(stdoutRead, buf, sizeof(buf) - 1, &bytesRead, nullptr) && bytesRead > 0) {
            buf[bytesRead] = '\0';
            std::string* chunk = new std::string(buf, bytesRead);
            if (!PostMessageA(g_shellWnd, WM_APP_APPEND_OUTPUT, 0, reinterpret_cast<LPARAM>(chunk))) {
                delete chunk;
                break;
            }
        }
        PostMessageA(g_shellWnd, WM_APP_PROC_ENDED, 0, 0);
    }).detach();
}

void runNvmCommandInShell(const std::string& args, const std::string& bannerTitle) {
    if (!g_shellWnd) return;
    ShowWindow(g_shellWnd, SW_RESTORE);
    SetForegroundWindow(g_shellWnd);

    stopShellProcess();
    appendShellText("\n================ " + bannerTitle + " ================\n");

    if (!fileExists(g_nvmPath)) {
        appendShellText("[Error] nvm.exe not found at: " + g_nvmPath + "\n");
        return;
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE stdoutRead = nullptr, stdoutWrite = nullptr;
    if (!CreatePipe(&stdoutRead, &stdoutWrite, &sa, 0)) {
        appendShellText("[Error] Failed to create output pipe.\n");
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
    std::string cmd = "\"" + g_nvmPath + "\" " + args;
    std::vector<char> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back('\0');

    BOOL ok = CreateProcessA(
        nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);

    CloseHandle(stdoutWrite);

    if (!ok) {
        CloseHandle(stdoutRead);
        appendShellText("[Error] Failed to start: " + cmd + "\n");
        startShellProcess(true);
        return;
    }

    std::thread([stdoutRead, hProc = pi.hProcess, hThread = pi.hThread]() {
        char buf[2048];
        DWORD bytesRead = 0;
        while (ReadFile(stdoutRead, buf, sizeof(buf) - 1, &bytesRead, nullptr) && bytesRead > 0) {
            buf[bytesRead] = '\0';
            std::string* chunk = new std::string(buf, bytesRead);
            if (!PostMessageA(g_shellWnd, WM_APP_APPEND_OUTPUT, 0, reinterpret_cast<LPARAM>(chunk))) {
                delete chunk;
                break;
            }
        }
        WaitForSingleObject(hProc, INFINITE);
        CloseHandle(stdoutRead);
        CloseHandle(hProc);
        CloseHandle(hThread);
        std::string* doneMsg = new std::string("\n[Process finished]\n");
        if (!PostMessageA(g_shellWnd, WM_APP_APPEND_OUTPUT, 1, reinterpret_cast<LPARAM>(doneMsg))) {
            delete doneMsg;
        }
    }).detach();
}

HMENU createIdleMenu(bool isEditor) {
    HMENU hMenuBar = CreateMenu();

    HMENU hFile = CreatePopupMenu();
    AppendMenuA(hFile, MF_STRING, IDM_FILE_NEW, "New .ng File\tCtrl+N");
    AppendMenuA(hFile, MF_STRING, IDM_FILE_OPEN, "Open .ng...\tCtrl+O");
    if (isEditor) {
        AppendMenuA(hFile, MF_SEPARATOR, 0, nullptr);
        AppendMenuA(hFile, MF_STRING, IDM_FILE_SAVE, "Save\tCtrl+S");
        AppendMenuA(hFile, MF_STRING, IDM_FILE_SAVEAS, "Save As...");
    }
    AppendMenuA(hFile, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hFile, MF_STRING, IDM_FILE_EXIT, "Exit\tAlt+F4");
    AppendMenuA(hMenuBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hFile), "&File");

    HMENU hEdit = CreatePopupMenu();
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_UNDO, "Undo\tCtrl+Z");
    AppendMenuA(hEdit, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_CUT, "Cut\tCtrl+X");
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_COPY, "Copy\tCtrl+C");
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_PASTE, "Paste\tCtrl+V");
    AppendMenuA(hEdit, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hEdit, MF_STRING, IDM_EDIT_SELALL, "Select All\tCtrl+A");
    AppendMenuA(hMenuBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hEdit), "&Edit");

    HMENU hShell = CreatePopupMenu();
    AppendMenuA(hShell, MF_STRING, IDM_SHELL_RESTART, "Restart Shell\tCtrl+F6");
    AppendMenuA(hShell, MF_STRING, IDM_SHELL_CLEAR, "Clear Output");
    AppendMenuA(hMenuBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hShell), "&Shell");

    if (isEditor) {
        HMENU hRun = CreatePopupMenu();
        AppendMenuA(hRun, MF_STRING, IDM_RUN_MODULE, "Run Module\tF5");
        AppendMenuA(hRun, MF_STRING, IDM_RUN_COMPILE, "Compile to .ngc");
        AppendMenuA(hMenuBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hRun), "&Run");
    }

    HMENU hHelp = CreatePopupMenu();
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_MANUALS, "Naag Manuals");
    AppendMenuA(hHelp, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_ABOUT, "About Naag IDLE");
    AppendMenuA(hMenuBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hHelp), "&Help");

    return hMenuBar;
}

void openManuals(HWND owner) {
    std::string candidates[] = {
        g_exeDir + "\\..\\Doc\\docs.html",
        g_exeDir + "\\Doc\\docs.html",
        g_exeDir + "\\..\\README.md",
        g_exeDir + "\\README.md"
    };
    for (const auto& path : candidates) {
        if (fileExists(path)) {
            ShellExecuteA(owner, "open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
    }
    ShellExecuteA(owner, "open", "https://ar-labs-theta.vercel.app/docs", nullptr, nullptr, SW_SHOWNORMAL);
}

void showAbout(HWND owner) {
    MessageBoxA(
        owner,
        "Naag IDLE 1.0.0\n"
        "Native Win32 IDE & Interactive Shell for Naag (NVM v1.0)\n\n"
        "Developed by Anuj Rawal | A.R. Labs\n"
        "https://ar-labs-theta.vercel.app/",
        "About Naag IDLE",
        MB_OK | MB_ICONINFORMATION);
}

void updateEditorTitle(EditorState* st) {
    std::string name = st->filePath.empty() ? "untitled.ng" : getFileName(st->filePath);
    std::string title = (st->isModified ? "*" : "") + name + " - Naag IDLE";
    SetWindowTextA(st->hwnd, title.c_str());
}

void updateEditorStatus(EditorState* st) {
    DWORD selStart = 0, selEnd = 0;
    SendMessageA(st->edit, EM_GETSEL, reinterpret_cast<WPARAM>(&selStart), reinterpret_cast<LPARAM>(&selEnd));
    LRESULT lineIdx = SendMessageA(st->edit, EM_LINEFROMCHAR, selStart, 0);
    LRESULT lineStart = SendMessageA(st->edit, EM_LINEINDEX, lineIdx, 0);
    int col = static_cast<int>(selStart - static_cast<DWORD>(lineStart)) + 1;
    int line = static_cast<int>(lineIdx) + 1;

    std::ostringstream ss;
    ss << "  Ln: " << line << "  Col: " << col;
    if (!st->filePath.empty()) {
        ss << "   |   " << st->filePath;
    }
    SetWindowTextA(st->status, ss.str().c_str());
}

bool saveEditorToFile(EditorState* st, const std::string& path) {
    std::string text = toLf(getWindowTextStr(st->edit));
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        MessageBoxA(st->hwnd, ("Failed to save file:\n" + path).c_str(), "Save Error", MB_OK | MB_ICONERROR);
        return false;
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    st->filePath = path;
    st->isModified = false;
    SendMessageA(st->edit, EM_SETMODIFY, FALSE, 0);
    updateEditorTitle(st);
    updateEditorStatus(st);
    return true;
}

bool saveEditorAs(EditorState* st) {
    char fileBuf[MAX_PATH] = "untitled.ng";
    if (!st->filePath.empty()) {
        lstrcpynA(fileBuf, st->filePath.c_str(), MAX_PATH);
    }
    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = st->hwnd;
    ofn.lpstrFilter = "Naag Source Files (*.ng)\0*.ng\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = "ng";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (GetSaveFileNameA(&ofn)) {
        return saveEditorToFile(st, fileBuf);
    }
    return false;
}

bool saveEditor(EditorState* st) {
    if (st->filePath.empty()) {
        return saveEditorAs(st);
    }
    return saveEditorToFile(st, st->filePath);
}

LRESULT CALLBACK EditorEditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    EditorState* st = reinterpret_cast<EditorState*>(GetWindowLongPtrA(GetParent(hwnd), GWLP_USERDATA));
    LRESULT res = CallWindowProcA(g_origEditorEditProc, hwnd, msg, wParam, lParam);
    if (st && (msg == WM_KEYUP || msg == WM_LBUTTONUP || msg == WM_CHAR)) {
        updateEditorStatus(st);
    }
    return res;
}

LRESULT CALLBACK EditorWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    EditorState* st = reinterpret_cast<EditorState*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));

    switch (msg) {
        case WM_CREATE: {
            CREATESTRUCTA* cs = reinterpret_cast<CREATESTRUCTA*>(lParam);
            st = reinterpret_cast<EditorState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            st->edit = CreateWindowExA(
                WS_EX_CLIENTEDGE, "EDIT", "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
                    ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN,
                0, 0, 100, 100, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EDIT_MAIN)),
                g_hInst, nullptr);
            SendMessageA(st->edit, WM_SETFONT, reinterpret_cast<WPARAM>(g_monoFont), TRUE);
            SendMessageA(st->edit, EM_SETLIMITTEXT, 0, 0);
            g_origEditorEditProc = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrA(st->edit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditorEditSubclassProc)));

            st->status = CreateWindowExA(
                0, "STATIC", "  Ln: 1  Col: 1",
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                0, 0, 100, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_STATUS_BAR)),
                g_hInst, nullptr);
            SendMessageA(st->status, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);

            updateEditorTitle(st);
            return 0;
        }
        case WM_SIZE: {
            if (st && st->edit && st->status) {
                int w = LOWORD(lParam);
                int h = HIWORD(lParam);
                int statusH = 24;
                MoveWindow(st->edit, 0, 0, w, (h > statusH ? h - statusH : 0), TRUE);
                MoveWindow(st->status, 0, (h > statusH ? h - statusH : 0), w, statusH, TRUE);
            }
            return 0;
        }
        case WM_SETFOCUS:
            if (st && st->edit) SetFocus(st->edit);
            return 0;
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (HIWORD(wParam) == EN_CHANGE && st && reinterpret_cast<HWND>(lParam) == st->edit) {
                bool mod = SendMessageA(st->edit, EM_GETMODIFY, 0, 0) != 0;
                if (mod != st->isModified) {
                    st->isModified = mod;
                    updateEditorTitle(st);
                }
                return 0;
            }
            if (id == IDM_FILE_NEW || id == IDM_FILE_OPEN || id == IDM_FILE_EXIT ||
                id == IDM_SHELL_RESTART || id == IDM_SHELL_CLEAR ||
                id == IDM_HELP_MANUALS || id == IDM_HELP_ABOUT) {
                SendMessageA(g_shellWnd, WM_COMMAND, wParam, lParam);
                return 0;
            }
            if (!st) break;
            switch (id) {
                case IDM_FILE_SAVE:
                    saveEditor(st);
                    return 0;
                case IDM_FILE_SAVEAS:
                    saveEditorAs(st);
                    return 0;
                case IDM_EDIT_UNDO:
                    SendMessageA(st->edit, EM_UNDO, 0, 0);
                    return 0;
                case IDM_EDIT_CUT:
                    SendMessageA(st->edit, WM_CUT, 0, 0);
                    return 0;
                case IDM_EDIT_COPY:
                    SendMessageA(st->edit, WM_COPY, 0, 0);
                    return 0;
                case IDM_EDIT_PASTE:
                    SendMessageA(st->edit, WM_PASTE, 0, 0);
                    return 0;
                case IDM_EDIT_SELALL:
                    SendMessageA(st->edit, EM_SETSEL, 0, -1);
                    return 0;
                case IDM_RUN_MODULE: {
                    if (st->filePath.empty() || st->isModified) {
                        if (!saveEditor(st)) return 0;
                    }
                    runNvmCommandInShell("\"" + st->filePath + "\"", "RUN: " + st->filePath);
                    return 0;
                }
                case IDM_RUN_COMPILE: {
                    if (st->filePath.empty() || st->isModified) {
                        if (!saveEditor(st)) return 0;
                    }
                    runNvmCommandInShell("compile \"" + st->filePath + "\"", "COMPILE: " + st->filePath);
                    return 0;
                }
            }
            break;
        }
        case WM_CLOSE: {
            if (st && st->isModified) {
                std::string name = st->filePath.empty() ? "untitled.ng" : getFileName(st->filePath);
                int ans = MessageBoxA(
                    hwnd, ("Save changes to " + name + "?").c_str(),
                    "Naag IDLE", MB_YESNOCANCEL | MB_ICONQUESTION);
                if (ans == IDCANCEL) return 0;
                if (ans == IDYES && !saveEditor(st)) return 0;
            }
            DestroyWindow(hwnd);
            return 0;
        }
        case WM_DESTROY: {
            if (st) {
                for (auto it = g_editors.begin(); it != g_editors.end(); ++it) {
                    if (*it == st) {
                        g_editors.erase(it);
                        break;
                    }
                }
                delete st;
                SetWindowLongPtrA(hwnd, GWLP_USERDATA, 0);
            }
            return 0;
        }
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

void openEditorWindow(const std::string& path) {
    EditorState* st = new EditorState();
    st->filePath = path;

    HWND hwnd = CreateWindowExA(
        0, "NaagIdleEditorClass", "untitled.ng - Naag IDLE",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 820, 600,
        nullptr, createIdleMenu(true), g_hInst, st);

    if (!hwnd) {
        delete st;
        return;
    }

    if (!path.empty()) {
        std::ifstream in(path, std::ios::binary);
        if (in) {
            std::ostringstream ss;
            ss << in.rdbuf();
            std::string content = toCrLf(ss.str());
            SetWindowTextA(st->edit, content.c_str());
            SendMessageA(st->edit, EM_SETMODIFY, FALSE, 0);
            st->isModified = false;
            updateEditorTitle(st);
            updateEditorStatus(st);
        }
    }

    g_editors.push_back(st);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetFocus(st->edit);
}

void openFileDialog(HWND owner) {
    char fileBuf[MAX_PATH] = "";
    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = "Naag Source Files (*.ng)\0*.ng\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameA(&ofn)) {
        openEditorWindow(fileBuf);
    }
}

LRESULT CALLBACK ShellEditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_KEYDOWN) {
        if (wParam == VK_RETURN) {
            int totalLen = GetWindowTextLengthA(hwnd);
            std::string allText = getWindowTextStr(hwnd);
            std::string userLine;
            if (g_inputStartPos <= totalLen) {
                userLine = allText.substr(static_cast<size_t>(g_inputStartPos));
            }
            userLine = toLf(userLine);
            appendShellText("\n");
            if (g_shellRunning && g_childStdinWrite) {
                std::string toSend = userLine + "\n";
                DWORD written = 0;
                WriteFile(g_childStdinWrite, toSend.data(), static_cast<DWORD>(toSend.size()), &written, nullptr);
            } else {
                startShellProcess(false);
            }
            return 0;
        }
        if (wParam == VK_BACK) {
            DWORD s = 0, e = 0;
            SendMessageA(hwnd, EM_GETSEL, reinterpret_cast<WPARAM>(&s), reinterpret_cast<LPARAM>(&e));
            if (static_cast<int>(s) <= g_inputStartPos && s == e) {
                return 0;
            }
        }
        if (wParam == VK_HOME) {
            int len = GetWindowTextLengthA(hwnd);
            if (g_inputStartPos <= len) {
                SendMessageA(hwnd, EM_SETSEL, static_cast<WPARAM>(g_inputStartPos), static_cast<LPARAM>(g_inputStartPos));
                return 0;
            }
        }
    } else if (msg == WM_CHAR && wParam == '\r') {
        return 0;
    }
    return CallWindowProcA(g_origShellEditProc, hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK ShellWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_shellEdit = CreateWindowExA(
                WS_EX_CLIENTEDGE, "EDIT", "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
                    ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN,
                0, 0, 100, 100, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EDIT_MAIN)),
                g_hInst, nullptr);
            SendMessageA(g_shellEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_monoFont), TRUE);
            SendMessageA(g_shellEdit, EM_SETLIMITTEXT, 0, 0);
            g_origShellEditProc = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrA(g_shellEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ShellEditSubclassProc)));

            g_shellStatus = CreateWindowExA(
                0, "STATIC", "  Naag 1.0.0 Shell  |  Type code at >>> or File -> New .ng File (F5 to Run)",
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                0, 0, 100, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_STATUS_BAR)),
                g_hInst, nullptr);
            SendMessageA(g_shellStatus, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
            return 0;
        }
        case WM_SIZE: {
            int w = LOWORD(lParam);
            int h = HIWORD(lParam);
            int statusH = 24;
            if (g_shellEdit) MoveWindow(g_shellEdit, 0, 0, w, (h > statusH ? h - statusH : 0), TRUE);
            if (g_shellStatus) MoveWindow(g_shellStatus, 0, (h > statusH ? h - statusH : 0), w, statusH, TRUE);
            return 0;
        }
        case WM_SETFOCUS:
            if (g_shellEdit) SetFocus(g_shellEdit);
            return 0;
        case WM_APP_APPEND_OUTPUT: {
            std::string* chunk = reinterpret_cast<std::string*>(lParam);
            if (chunk) {
                appendShellText(*chunk);
                delete chunk;
            }
            if (wParam == 1) {
                startShellProcess(false);
            }
            return 0;
        }
        case WM_APP_PROC_ENDED:
            g_shellRunning = false;
            return 0;
        case WM_COMMAND: {
            switch (LOWORD(wParam)) {
                case IDM_FILE_NEW:
                    openEditorWindow("");
                    return 0;
                case IDM_FILE_OPEN:
                    openFileDialog(hwnd);
                    return 0;
                case IDM_FILE_EXIT:
                    PostMessageA(hwnd, WM_CLOSE, 0, 0);
                    return 0;
                case IDM_EDIT_UNDO:
                    SendMessageA(g_shellEdit, EM_UNDO, 0, 0);
                    return 0;
                case IDM_EDIT_CUT:
                    SendMessageA(g_shellEdit, WM_CUT, 0, 0);
                    return 0;
                case IDM_EDIT_COPY:
                    SendMessageA(g_shellEdit, WM_COPY, 0, 0);
                    return 0;
                case IDM_EDIT_PASTE:
                    SendMessageA(g_shellEdit, WM_PASTE, 0, 0);
                    return 0;
                case IDM_EDIT_SELALL:
                    SendMessageA(g_shellEdit, EM_SETSEL, 0, -1);
                    return 0;
                case IDM_SHELL_RESTART:
                    startShellProcess(true);
                    return 0;
                case IDM_SHELL_CLEAR:
                    SetWindowTextA(g_shellEdit, "");
                    g_inputStartPos = 0;
                    startShellProcess(false);
                    return 0;
                case IDM_HELP_MANUALS:
                    openManuals(hwnd);
                    return 0;
                case IDM_HELP_ABOUT:
                    showAbout(hwnd);
                    return 0;
            }
            break;
        }
        case WM_CLOSE:
            stopShellProcess();
            DestroyWindow(hwnd);
            return 0;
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

    char modPath[MAX_PATH] = "";
    GetModuleFileNameA(nullptr, modPath, MAX_PATH);
    g_exeDir = getDirName(modPath);
    g_nvmPath = g_exeDir + "\\nvm.exe";

    g_monoFont = CreateFontA(
        -15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
    g_uiFont = CreateFontA(
        -12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");

    WNDCLASSA shellWc{};
    shellWc.lpfnWndProc = ShellWndProc;
    shellWc.hInstance = hInstance;
    shellWc.lpszClassName = "NaagIdleShellClass";
    shellWc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    shellWc.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
    shellWc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassA(&shellWc);

    WNDCLASSA editorWc{};
    editorWc.lpfnWndProc = EditorWndProc;
    editorWc.hInstance = hInstance;
    editorWc.lpszClassName = "NaagIdleEditorClass";
    editorWc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    editorWc.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
    editorWc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassA(&editorWc);

    g_shellWnd = CreateWindowExA(
        0, "NaagIdleShellClass", "Naag IDLE Shell 1.0.0",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 880, 620,
        nullptr, createIdleMenu(false), hInstance, nullptr);

    if (!g_shellWnd) return 1;

    ShowWindow(g_shellWnd, nCmdShow);
    UpdateWindow(g_shellWnd);
    startShellProcess(false);

    if (lpCmdLine && lpCmdLine[0] != '\0') {
        std::string arg = stripQuotes(lpCmdLine);
        if (!arg.empty() && fileExists(arg)) {
            openEditorWindow(arg);
        }
    }

    ACCEL accels[] = {
        {FCONTROL | FVIRTKEY, 'N', IDM_FILE_NEW},
        {FCONTROL | FVIRTKEY, 'O', IDM_FILE_OPEN},
        {FCONTROL | FVIRTKEY, 'S', IDM_FILE_SAVE},
        {FCONTROL | FVIRTKEY, 'A', IDM_EDIT_SELALL},
        {FCONTROL | FVIRTKEY, VK_F6, IDM_SHELL_RESTART},
        {FVIRTKEY, VK_F5, IDM_RUN_MODULE}
    };
    HACCEL hAccel = CreateAcceleratorTableA(accels, sizeof(accels) / sizeof(accels[0]));

    MSG msg;
    while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
        HWND activeWnd = GetActiveWindow();
        if (!hAccel || !TranslateAcceleratorA(activeWnd ? activeWnd : g_shellWnd, hAccel, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }

    if (hAccel) DestroyAcceleratorTable(hAccel);
    if (g_monoFont) DeleteObject(g_monoFont);
    if (g_uiFont) DeleteObject(g_uiFont);
    return static_cast<int>(msg.wParam);
}
