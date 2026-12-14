/*
 * StealthLiteInjector.exe - Lightweight, robust DLL injector
 * Build: g++ -O2 -s -o StealthLiteInjector.exe injector.cpp
 * Purpose: Inject DLLs into processes by PID (legitimate debugging/test only)
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <iostream>
#include <string>
#include <system_error>

// Minimal injection: allocate memory, write path, create remote thread with LoadLibrary
bool InjectDLL(DWORD dwPid, const std::wstring& szDllPath) {
    // 1. Open process with minimal required privileges
    HANDLE hProcess = OpenProcess(
        PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
        FALSE, dwPid);
    if (!hProcess) {
        std::wcerr << L"OpenProcess failed: " << GetLastError() << std::endl;
        return false;
    }

    // 2. Allocate memory for the DLL path string
    SIZE_T dwSize = (szDllPath.size() + 1) * sizeof(wchar_t);
    LPVOID pDllPath = VirtualAllocEx(hProcess, nullptr, dwSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!pDllPath) {
        std::wcerr << L"VirtualAllocEx failed: " << GetLastError() << std::endl;
        CloseHandle(hProcess);
        return false;
    }

    // 3. Write the DLL path into target process memory
    if (!WriteProcessMemory(hProcess, pDllPath, szDllPath.c_str(), dwSize, nullptr)) {
        std::wcerr << L"WriteProcessMemory failed: " << GetLastError() << std::endl;
        VirtualFreeEx(hProcess, pDllPath, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return false;
    }

    // 4. Resolve LoadLibraryW in the target process (no dependencies)
    LPVOID pLoadLibrary = (LPVOID)GetProcAddress(GetModuleHandleW(L"kernel32"), "LoadLibraryW");
    if (!pLoadLibrary) {
        std::wcerr << L"GetProcAddress failed: " << GetLastError() << std::endl;
        VirtualFreeEx(hProcess, pDllPath, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return false;
    }

    // 5. Create remote thread calling LoadLibraryW
    HANDLE hThread = CreateRemoteThread(hProcess, nullptr, 0,
                                        (LPTHREAD_START_ROUTINE)pLoadLibrary, pDllPath, 0, nullptr);
    if (!hThread) {
        std::wcerr << L"CreateRemoteThread failed: " << GetLastError() << std::endl;
        VirtualFreeEx(hProcess, pDllPath, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return false;
    }

    // 6. Wait for the thread to complete (DLL loaded)
    WaitForSingleObject(hThread, INFINITE);

    // 7. Clean up
    DWORD dwExitCode = 0;
    GetExitCodeThread(hThread, &dwExitCode);
    CloseHandle(hThread);
    VirtualFreeEx(hProcess, pDllPath, 0, MEM_RELEASE);
    CloseHandle(hProcess);

    if (dwExitCode != 1) {
        std::wcerr << L"LoadLibrary failed in target: exit code " << dwExitCode << std::endl;
        return false;
    }

    std::wcout << L"[+] DLL injected: " << szDllPath << L" (PID: " << dwPid << L")" << std::endl;
    return true;
}

int wmain(int argc, wchar_t* argv[]) {
    if (argc != 3) {
        std::wcerr << L"Usage: " << argv[0] << L" <pid> <path_to_dll>" << std::endl;
        return 1;
    }

    DWORD dwPid = (DWORD)_wtoi(argv[1]);
    std::wstring szDllPath(argv[2]);

    if (dwPid == 0 || szDllPath.empty()) {
        std::wcerr << L"Invalid arguments" << std::endl;
        return 1;
    }

    bool bSuccess = InjectDLL(dwPid, szDllPath);
    return bSuccess ? 0 : 1;
}
