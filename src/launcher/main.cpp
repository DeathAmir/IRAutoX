#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <string>
#include <vector>
#include <cstdlib>

static HWND ipEdit, portEdit, pathEdit, statusText;
static HINSTANCE instance;
static const int ID_CONNECT = 1001, ID_BROWSE = 1002;

static std::wstring get_text(HWND h) {
    int n = GetWindowTextLengthW(h);
    std::wstring s(static_cast<size_t>(n) + 1, L'\\0');
    GetWindowTextW(h, s.data(), n + 1);
    s.resize(n);
    return s;
}

static void set_status(const wchar_t* s) { SetWindowTextW(statusText, s); }

static bool inject(HANDLE process, const std::wstring& dll) {
    SIZE_T bytes = (dll.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) return false;
    bool ok = WriteProcessMemory(process, remote, dll.c_str(), bytes, nullptr) != FALSE;
    auto load = reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
    HANDLE thread = ok && load ? CreateRemoteThread(process, nullptr, 0, load, remote, 0, nullptr) : nullptr;
    if (!thread) { VirtualFreeEx(process, remote, 0, MEM_RELEASE); return false; }
    WaitForSingleObject(thread, 10000);
    DWORD result = 0; GetExitCodeThread(thread, &result);
    CloseHandle(thread); VirtualFreeEx(process, remote, 0, MEM_RELEASE);
    return result != 0;
}

static void connect_game() {
    std::wstring exe = get_text(pathEdit), ip = get_text(ipEdit), port = get_text(portEdit);
    if (exe.empty() || GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
        set_status(L"Select a valid gta_sa.exe first."); return;
    }
    wchar_t modulePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, modulePath, MAX_PATH);
    std::wstring dir(modulePath);
    dir.resize(dir.find_last_of(L"\\/") + 1);
    std::wstring dll = dir + L"IRAutoXClient.dll";
    if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) {
        set_status(L"IRAutoXClient.dll is missing beside the launcher."); return;
    }
    std::wstring server = ip + L":" + port;
    SetEnvironmentVariableW(L"IRAUTOX_SERVER", server.c_str());
    STARTUPINFOW si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring command = L"\\"" + exe + L"\\"";
    std::wstring gameDir = exe.substr(0, exe.find_last_of(L"\\/"));
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED, nullptr, gameDir.c_str(), &si, &pi)) {
        set_status(L"Could not start GTA San Andreas."); return;
    }
    if (!inject(pi.hProcess, dll)) {
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        set_status(L"Client injection failed. Check 32-bit GTA SA 1.0 US."); return;
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    set_status(L"GTA started. Networking client injected.");
}

static LRESULT CALLBACK wndproc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        CreateWindowW(L"STATIC", L"Server IP", WS_CHILD | WS_VISIBLE, 24, 22, 90, 22, wnd, nullptr, instance, nullptr);
        ipEdit = CreateWindowW(L"EDIT", L"127.0.0.1", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 120, 20, 190, 26, wnd, nullptr, instance, nullptr);
        CreateWindowW(L"STATIC", L"Port", WS_CHILD | WS_VISIBLE, 24, 60, 90, 22, wnd, nullptr, instance, nullptr);
        portEdit = CreateWindowW(L"EDIT", L"7777", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 120, 58, 190, 26, wnd, nullptr, instance, nullptr);
        CreateWindowW(L"STATIC", L"GTA SA executable", WS_CHILD | WS_VISIBLE, 24, 98, 120, 22, wnd, nullptr, instance, nullptr);
        pathEdit = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 24, 124, 286, 26, wnd, nullptr, instance, nullptr);
        CreateWindowW(L"BUTTON", L"Browse", WS_CHILD | WS_VISIBLE, 320, 124, 80, 26, wnd, reinterpret_cast<HMENU>(ID_BROWSE), instance, nullptr);
        CreateWindowW(L"BUTTON", L"Connect", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 24, 170, 376, 34, wnd, reinterpret_cast<HMENU>(ID_CONNECT), instance, nullptr);
        statusText = CreateWindowW(L"STATIC", L"Ready", WS_CHILD | WS_VISIBLE, 24, 216, 376, 36, wnd, nullptr, instance, nullptr);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == ID_CONNECT) connect_game();
        if (LOWORD(wp) == ID_BROWSE) {
            wchar_t file[MAX_PATH] = L"";
            OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = wnd;
            ofn.lpstrFilter = L"GTA San Andreas (gta_sa.exe)\\0gta_sa.exe\\0Executable files\\0*.exe\\0\\0";
            ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH; ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
            if (GetOpenFileNameW(&ofn)) SetWindowTextW(pathEdit, file);
        }
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE h, HINSTANCE, PWSTR, int show) {
    instance = h;
    INITCOMMONCONTROLSEX cc{sizeof(cc), ICC_STANDARD_CLASSES}; InitCommonControlsEx(&cc);
    WNDCLASSW wc{}; wc.lpfnWndProc = wndproc; wc.hInstance = h;
    wc.lpszClassName = L"IRAutoXLauncher"; wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    HWND wnd = CreateWindowW(wc.lpszClassName, L"IRAutoX", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                             CW_USEDEFAULT, CW_USEDEFAULT, 440, 310, nullptr, nullptr, h, nullptr);
    ShowWindow(wnd, show);
    MSG msg{}; while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
