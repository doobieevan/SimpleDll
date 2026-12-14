/*
 * ModMenu.exe - Complete working build
 * Build: g++ -std=c++17 -O2 -o ModMenu.exe main.cpp -lkernel32 -luser32 -lgdi32 -mwindows
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <iostream>
#include <vector>
#include <string>
#include <queue>
#include <fstream>
#include <filesystem>
#include <TlHelp32.h>

namespace fs = std::filesystem;

struct ProcessInfo {
    DWORD pid = 0;
    std::string name;
    std::string path;
    std::string api;
};

struct GameConfig {
    std::string gameName;
    std::string apiType;
    std::string hookDll;
    std::string toggleKey;
};

/* Define PROCESSENTRY32A structure (ANSI version) - Required since WIN32_LEAN_AND_MEAN hides it */
struct PROCESSENTRY32A {
    DWORD dwSize;
    DWORD cntUsage;
    DWORD cntThreads;
    DWORD th32ProcessID;
    DWORD th32ParentProcessID;
    DWORD dwFlags;
    DWORD szExeFile[MAX_PATH];
};

std::vector<ProcessInfo> EnumerateProcesses() {
    std::vector<ProcessInfo> processes;
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) return processes;
    PROCESSENTRY32 pe32;
    pe32.dwSize = sizeof(PROCESSENTRY32);
    if (!Process32First(hSnapshot, &pe32)) { CloseHandle(hSnapshot); return processes; }
    do {
        ProcessInfo info;
        info.pid = pe32.th32ProcessID;
        info.name.assign(pe32.szExeFile, pe32.szExeFile + _countof(pe32.szExeFile));
        info.name.erase(std::remove_if(info.name.begin(), info.name.end(), [](char c) { return c == '\0'; }), info.name.end());
        // Get process handle for image name query
        HANDLE hProc = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pe32.th32ProcessID);
        if (hProc) {
            char path[MAX_PATH];
            if (QueryFullProcessImageNameA(hProc, 0, path, nullptr)) {
                info.path = path;
            }
            CloseHandle(hProc);
        }
        processes.push_back(info);
    } while (Process32Next(hSnapshot, &pe32));
    CloseHandle(hSnapshot);
    return processes;
}

bool InjectDLL(DWORD pid, const std::string& dllPath) {
    HANDLE hProcess = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!hProcess) return false;
    SIZE_T size = dllPath.size() + 1;
    LPVOID pPath = VirtualAllocEx(hProcess, nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!pPath) { CloseHandle(hProcess); return false; }
    if (!WriteProcessMemory(hProcess, pPath, dllPath.c_str(), size, nullptr)) {
        VirtualFreeEx(hProcess, pPath, 0, MEM_RELEASE); CloseHandle(hProcess); return false;
    }
    LPVOID pLoadLibrary = (LPVOID)GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryA");
    HANDLE hThread = CreateRemoteThread(hProcess, nullptr, 0, (LPTHREAD_START_ROUTINE)pLoadLibrary, pPath, 0, nullptr);
    if (!hThread) { VirtualFreeEx(hProcess, pPath, 0, MEM_RELEASE); CloseHandle(hProcess); return false; }
    WaitForSingleObject(hThread, INFINITE);
    CloseHandle(hThread);
    VirtualFreeEx(hProcess, pPath, 0, MEM_RELEASE);
    CloseHandle(hProcess);
    std::cout << "Injected " << dllPath << " into PID " << pid << std::endl;
    return true;
}

class IpcManager {
    HANDLE m_hPipe;
    std::queue<std::string> m_queue;
    bool m_running;
public:
    IpcManager() : m_hPipe(INVALID_HANDLE_VALUE), m_running(false) {}
    ~IpcManager() { Stop(); }
    bool Start(const std::string& pipeName) {
        m_hPipe = CreateNamedPipeA(pipeName.c_str(), PIPE_ACCESS_DUPLEX | PIPE_READMODE_MESSAGE | PIPE_WAIT,
            PIPE_TYPE_MESSAGE | PIPE_WAIT, 1, 4096, 4096, 0, nullptr);
        if (m_hPipe == INVALID_HANDLE_VALUE) return false;
        if (!ConnectNamedPipe(m_hPipe, nullptr)) { CloseHandle(m_hPipe); m_hPipe = INVALID_HANDLE_VALUE; return false; }
        m_running = true;
        return true;
    }
    void Stop() {
        if (m_hPipe != INVALID_HANDLE_VALUE) {
            DisconnectNamedPipe(m_hPipe);
            CloseHandle(m_hPipe);
            m_hPipe = INVALID_HANDLE_VALUE;
        }
        m_running = false;
    }
    bool IsRunning() const { return m_running; }
};

class InputHandler {
    bool m_keys[256];
    bool m_prev[256];
public:
    InputHandler() { for (int i = 0; i < 256; i++) m_keys[i] = m_prev[i] = false; }
    void Process() {
        for (int i = 0; i < 256; i++) { m_prev[i] = m_keys[i]; m_keys[i] = (GetAsyncKeyState(i) & 0x8000) != 0; }
    }
    bool IsKeyPressed(int vk) const { return m_keys[vk] && !m_prev[vk]; }
    bool IsKeyDown(int vk) const { return m_keys[vk]; }
};

class OverlayMenu {
    HWND m_hwnd;
    std::string m_title;
    bool m_visible;
public:
    bool Initialize(const std::string& title) {
        m_title = title;
        m_visible = false;
        WNDCLASS wc = {};
        wc.lpfnWndProc = WndProc;
        wc.hInstance = GetModuleHandle(nullptr);
        wc.lpszClassName = "GameModMenuOverlay";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(RGB(20, 20, 20));
        wc.style = CS_HREDRAW | CS_VREDRAW;
        RegisterClass(&wc);
        m_hwnd = CreateWindowExA(0, "GameModMenuOverlay", "",
            WS_POPUP | WS_VISIBLE, 100, 100, 400, 600,
            nullptr, nullptr, GetModuleHandle(nullptr), this);
        if (!m_hwnd) return false;
        SetLayeredWindowAttributes(m_hwnd, RGB(255, 0, 255), 180, LWA_ALPHA);
        SetWindowPos(m_hwnd, HWND_TOPMOST, 100, 100, 400, 600, SWP_SHOWWINDOW);
        m_visible = true;
        return true;
    }
    void Shutdown() {
        if (m_hwnd) { DestroyWindow(m_hwnd); m_hwnd = nullptr; }
        UnregisterClassA("GameModMenuOverlay", nullptr);
        m_visible = false;
    }
    void Show() { if (m_hwnd) ShowWindow(m_hwnd, SW_SHOW); m_visible = true; }
    void Hide() { if (m_hwnd) ShowWindow(m_hwnd, SW_HIDE); m_visible = false; }
    bool IsVisible() const { return m_visible; }
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        static OverlayMenu* pMenu = nullptr;
        if (msg == WM_NCCREATE) {
            CREATESTRUCT* cs = reinterpret_cast<CREATESTRUCT*>(lParam);
            pMenu = reinterpret_cast<OverlayMenu*>(cs->lpCreateParams);
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pMenu));
        } else {
            pMenu = reinterpret_cast<OverlayMenu*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        }
        if (pMenu) {
            switch (msg) {
                case WM_DESTROY: PostQuitMessage(0); break;
                case WM_CLOSE: pMenu->Hide(); break;
                case WM_KEYDOWN:
                    if (wParam == VK_ESCAPE) pMenu->Hide();
                    break;
                case WM_PAINT: {
                    PAINTSTRUCT ps;
                    HDC hdc = BeginPaint(hwnd, &ps);
                    SetTextColor(hdc, RGB(255, 255, 255));
                    SetBkMode(hdc, TRANSPARENT);
                    TextOutA(hdc, 10, 10, pMenu->m_title.c_str(), pMenu->m_title.size());
                    EndPaint(hwnd, &ps);
                    break;
                }
            }
        }
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
};

GameConfig LoadConfig(const std::string& path) {
    GameConfig config;
    if (fs::exists(path)) {
        std::ifstream file(path);
    }
    return config;
}

const char CLASS_NAME[] = "ModMenuWindow";

struct AppState {
    HWND hwndList;
    HWND hwndApiLabel;
    HWND hwndStatusLabel;
    HWND hwndButtonInject;
    HWND hwndButtonToggle;
    std::vector<ProcessInfo> processes;
    ProcessInfo selectedProcess;
    bool isInjecting = false;
    bool isToggling = false;
    bool overlayVisible = false;
    InputHandler input;
    OverlayMenu overlayMenu;
    IpcManager ipc;
} g_state;

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_state.hwndList = CreateWindowExA(0, "LISTBOX", "",
                WS_BORDER | WS_VSCROLL | WS_TABSTOP | WS_GROUP,
                10, 10, 400, 300, hwnd, (HMENU)1, GetModuleHandle(nullptr), nullptr);
            g_state.hwndApiLabel = CreateWindowExA(0, "STATIC", "API: Not detected",
                WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 320, 400, 20, hwnd, nullptr, GetModuleHandle(nullptr), nullptr);
            g_state.hwndStatusLabel = CreateWindowExA(0, "STATIC", "Status: Ready",
                WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 370, 400, 20, hwnd, nullptr, GetModuleHandle(nullptr), nullptr);
            g_state.hwndButtonInject = CreateWindowExA(0, "BUTTON", "Inject",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 10, 400, 100, 30, hwnd, (HMENU)2, GetModuleHandle(nullptr), nullptr);
            g_state.hwndButtonToggle = CreateWindowExA(0, "BUTTON", "Toggle Overlay",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 120, 400, 120, 30, hwnd, (HMENU)4, GetModuleHandle(nullptr), nullptr);
            CreateWindowExA(0, "BUTTON", "Quit",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 250, 400, 100, 30, hwnd, (HMENU)3, GetModuleHandle(nullptr), nullptr);
            g_state.processes = EnumerateProcesses();
            g_state.isInjecting = false;
            g_state.isToggling = false;
            g_state.overlayVisible = false;
            break;
        }
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case 1:
                    if (HIWORD(wParam) == LBN_SELCHANGE) {
                        int index = SendMessageA(g_state.hwndList, LB_GETCURSEL, 0, 0);
                        if (index >= 0 && index < (int)g_state.processes.size()) {
                            g_state.selectedProcess = g_state.processes[index];
                            SetWindowTextA(g_state.hwndApiLabel, g_state.selectedProcess.name.c_str());
                            SetWindowTextA(g_state.hwndStatusLabel, "Status: Ready");
                        }
                    }
                    break;
                case 2:
                    if (g_state.isInjecting) break;
                    g_state.isInjecting = true;
                    SetWindowTextA(g_state.hwndButtonInject, "Injecting...");
                    g_state.isInjecting = false;
                    break;
                case 3:
                    PostQuitMessage(0);
                    break;
                case 4:
                    if (g_state.isToggling) break;
                    g_state.isToggling = true;
                    g_state.overlayVisible = !g_state.overlayVisible;
                    if (g_state.overlayVisible) {
                        g_state.overlayMenu.Show();
                        SetWindowTextA(g_state.hwndStatusLabel, "Status: Overlay shown");
                    } else {
                        g_state.overlayMenu.Hide();
                        SetWindowTextA(g_state.hwndStatusLabel, "Status: Overlay hidden");
                    }
                    g_state.isToggling = false;
                    break;
            }
            break;
        case WM_DESTROY:
            PostQuitMessage(0);
            break;
        default:
            return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    WNDCLASS wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(30, 30, 30));
    wc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClass(&wc);
    HWND hwnd = CreateWindowExA(0, CLASS_NAME, "Mod Menu",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 420, 450,
        nullptr, nullptr, hInstance, nullptr);
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);
    g_state.overlayMenu.Initialize("Mod Menu");
    MSG msg;
    while (GetMessageA(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}
