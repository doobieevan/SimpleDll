/*
 * SimpleInjectorGUI.exe - Simple GUI for non-technical users
 * Lightweight wrapper around StealthLiteInjector.exe
 *
 * Features:
 * - PID input field
 * - DLL path input field
 * - Inject button
 * - Status label
 * - Log output
 *
 * Build: g++ -std=c++17 -O2 -s -o SimpleInjectorGUI.exe SimpleInjectorGUI.cpp
 *         -lkernel32 -luser32 -lgdi32
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <iostream>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <filesystem>

namespace fs = std::filesystem;

// ---- Main GUI app ----
class SimpleInjectorGUI {
    HWND m_hwnd;
    HWND m_hPID;
    HWND m_hDLLPath;
    HWND m_hBtnInject;
    HWND m_hBtnClear;
    HWND m_hStatus;
    HWND m_hLog;
    std::string m_title;
    bool m_visible;

public:
    bool Initialize(const std::string& title) {
        m_title = title;
        m_visible = false;
        WNDCLASS wc = {};
        wc.lpfnWndProc = WndProc;
        wc.hInstance = GetModuleHandle(nullptr);
        wc.lpszClassName = "SimpleInjectorGUI";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(RGB(30, 30, 30));
        wc.style = CS_HREDRAW | CS_VREDRAW;
        RegisterClass(&wc);

        m_hwnd = CreateWindowExA(0, "SimpleInjectorGUI", "",
            WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 500, 400,
            nullptr, nullptr, GetModuleHandle(nullptr), this);

        if (!m_hwnd) return false;

        SetLayeredWindowAttributes(m_hwnd, RGB(255, 0, 255), 180, LWA_ALPHA);
        SetWindowPos(m_hwnd, HWND_TOPMOST, 100, 100, 500, 400, SWP_SHOWWINDOW);
        m_visible = true;
        return true;
    }

    void CreateControls() {
        // PID input
        CreateWindowExA(0, "STATIC", "PID:",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 20, 60, 20, m_hwnd, nullptr, GetModuleHandle(nullptr), nullptr);
        m_hPID = CreateWindowExA(0, "EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_BORDER, 80, 20, 150, 20, m_hwnd, nullptr, GetModuleHandle(nullptr), nullptr);

        // DLL path input
        CreateWindowExA(0, "STATIC", "DLL Path:",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 50, 60, 20, m_hwnd, nullptr, GetModuleHandle(nullptr), nullptr);
        m_hDLLPath = CreateWindowExA(0, "EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_BORDER, 80, 50, 300, 20, m_hwnd, nullptr, GetModuleHandle(nullptr), nullptr);

        // Browse button
        CreateWindowExA(0, "BUTTON", "Browse...",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 380, 50, 80, 20, m_hwnd, nullptr, GetModuleHandle(nullptr), nullptr);

        // Inject button
        m_hBtnInject = CreateWindowExA(0, "BUTTON", "Inject DLL",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 20, 80, 120, 30, m_hwnd, (HMENU)1, GetModuleHandle(nullptr), nullptr);

        // Clear button
        m_hBtnClear = CreateWindowExA(0, "BUTTON", "Clear",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 150, 80, 120, 30, m_hwnd, (HMENU)2, GetModuleHandle(nullptr), nullptr);

        // Status
        m_hStatus = CreateWindowExA(0, "STATIC", "Ready",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 120, 400, 20, m_hwnd, nullptr, GetModuleHandle(nullptr), nullptr);

        // Log list
        m_hLog = CreateWindowExA(0, "LISTBOX", "",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY, 20, 140, 440, 230, m_hwnd, nullptr, GetModuleHandle(nullptr), nullptr);
    }

    void UpdateStatus(const std::string& msg) {
        SetWindowTextA(m_hStatus, msg.c_str());
    }

    void AddLog(const std::string& msg) {
        int index = SendMessageA(m_hLog, LB_ADDSTRING, 0, (LPARAM)msg.c_str());
        SendMessageA(m_hLog, LB_SETCURSEL, (WPARAM)index, 0);
    }

    void ClearLog() {
        SendMessageA(m_hLog, LB_RESETCONTENT, 0, 0);
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        static SimpleInjectorGUI* pGUI = nullptr;
        if (msg == WM_NCCREATE) {
            CREATESTRUCT* cs = reinterpret_cast<CREATESTRUCT*>(lParam);
            pGUI = reinterpret_cast<SimpleInjectorGUI*>(cs->lpCreateParams);
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pGUI));
        } else {
            pGUI = reinterpret_cast<SimpleInjectorGUI*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        }
        if (pGUI) {
            switch (msg) {
                case WM_DESTROY: PostQuitMessage(0); break;
                case WM_CLOSE: pGUI->Hide(); break;
                case WM_COMMAND:
                    switch (LOWORD(wParam)) {
                        case 1: // Inject button
                            pGUI->OnInject();
                            break;
                        case 2: // Clear button
                            pGUI->OnClear();
                            break;
                    }
                    break;
                case WM_PAINT: {
                    PAINTSTRUCT ps;
                    HDC hdc = BeginPaint(hwnd, &ps);
                    SetTextColor(hdc, RGB(255, 255, 255));
                    SetBkMode(hdc, TRANSPARENT);
                    TextOutA(hdc, 10, 10, pGUI->m_title.c_str(), pGUI->m_title.size());
                    EndPaint(hwnd, &ps);
                    break;
                }
            }
        }
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }

    void OnInject() {
        char pid[256];
        GetWindowTextA(m_hPID, pid, sizeof(pid));
        char dllPath[1024];
        GetWindowTextA(m_hDLLPath, dllPath, sizeof(dllPath));

        if (strlen(pid) == 0) {
            AddLog("[ERROR] Please enter PID");
            UpdateStatus("Error: No PID entered");
            return;
        }

        DWORD dwPid = atoi(pid);
        if (dwPid == 0) {
            AddLog("[ERROR] Invalid PID");
            UpdateStatus("Error: Invalid PID");
            return;
        }

        if (strlen(dllPath) == 0) {
            AddLog("[ERROR] Please enter DLL path");
            UpdateStatus("Error: No DLL path entered");
            return;
        }

        // Check if file exists
        if (!fs::exists(dllPath)) {
            AddLog("[ERROR] DLL not found: " + std::string(dllPath));
            UpdateStatus("Error: DLL not found");
            return;
        }

        // Run injector
        std::string command = "StealthLiteInjector.exe " + std::string(pid) + " \"" + std::string(dllPath) + "\"";
        int result = system(command.c_str());

        if (result == 0) {
            AddLog("[SUCCESS] DLL injected into PID " + std::string(pid));
            UpdateStatus("Success: DLL injected");
        } else {
            AddLog("[ERROR] Injection failed (exit code " + std::to_string(result) + ")");
            UpdateStatus("Error: Injection failed");
        }
    }

    void OnClear() {
        ClearLog();
        UpdateStatus("Ready");
    }

    void Show() { if (m_hwnd) ShowWindow(m_hwnd, SW_SHOW); }
    void Hide() { if (m_hwnd) ShowWindow(m_hwnd, SW_HIDE); }
};

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    SimpleInjectorGUI gui;
    gui.Initialize("Simple Injector");
    gui.CreateControls();
    gui.Show();

    MSG msg;
    while (GetMessageA(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}
