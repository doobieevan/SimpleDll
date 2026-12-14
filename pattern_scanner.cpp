/* pattern_scanner.cpp — Find a function's RVA by signature pattern in a target process
 * Build: g++ -std=c++17 -O2 -o pattern_scanner.exe pattern_scanner.cpp -lkernel32 -ladvapi32
 *
 * Usage:
 *   pattern_scanner.exe <pid> <module_name> "<signature>"
 *   example: pattern_scanner.exe 1234 d3d9.dll "8B 05 ?? ?? ?? ??"
 *
 * Signature format: hex bytes separated by spaces, with '?' as a wildcard.
 * Examples:
 *   "8B 05 ?? ?? ?? ??"   — mov eax, [rip+0xXXXX]
 *   "48 8B 05 ?? ?? ?? ??" — mov rax, [rip+0xXXXX]  (x64)
 *   "E8 ?? ?? ?? ?? C3"   — call <relative> followed by ret
 *
 * Output: RVA (hex), VADDR (hex), matched length, and the raw bytes found.
 * Use the RVA to get the absolute virtual address:
 *   VADDR = module_base + RVA
 * Use the VADDR to create a hook (MinHook, etc.).
 *
 * Legitimate / educational use only. Do not inject into processes you do
 * not own or have authorization to modify.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <string>
#include <algorithm>

// ---------------------------------------------------------------------------
// Signature parsing
// ---------------------------------------------------------------------------
// Parse a signature string into bytes, with '?' as wildcard.
// Example: "8B 05 ?? ?? ?? ??"  -> bytes {0x05, 0x08, 0x00, 0x00, 0x00, 0x00}
// and wildcards count = 4
struct SignaturePattern {
    std::vector<BYTE> bytes;
    std::vector<bool> wildcard;
    int length = 0;
};

bool ParseSignature(const std::string& sig, SignaturePattern& out) {
    out.bytes.clear();
    out.wildcard.clear();
    out.length = 0;

    if (sig.empty()) return false;

    // Split by whitespace
    std::istringstream stream(sig);
    std::string token;
    while (stream > token) {
        if (token == "?") {
            out.wildcard.push_back(true);
            out.bytes.push_back(0x00);
            out.length++;
        } else {
            // Remove any 0x prefix
            std::string hex = token;
            if (hex.substr(0, 2) == "0x" || hex.substr(0, 2) == "0X") {
                hex = hex.substr(2);
            }
            if (hex.length() != 2) {
                fprintf(stderr, "[-] Invalid hex byte: %s\n", token.c_str());
                return false;
            }
            char* end;
            long val = strtol(hex.c_str(), &end, 16);
            if (end == hex.c_str() || *end != '\0') {
                fprintf(stderr, "[-] Invalid hex byte: %s\n", token.c_str());
                return false;
            }
            out.bytes.push_back((BYTE)val);
            out.wildcard.push_back(false);
            out.length++;
        }
    }
    return out.length > 0;
}

// ---------------------------------------------------------------------------
// Module scanning
// ---------------------------------------------------------------------------
bool FindModuleBase(HANDLE hProcess, const std::wstring& moduleName, DWORD* baseAddress) {
    // Get the module list from the target process
    MODULEENTRY32W me32;
    me32.dwSize = sizeof(MODULEENTRY32W);

    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) {
        fprintf(stderr, "[-] CreateToolhelp32Snapshot failed: %lu\n", GetLastError());
        return false;
    }

    if (!Module32FirstW(hSnapshot, &me32)) {
        fprintf(stderr, "[-] Module32First failed: %lu\n", GetLastError());
        CloseHandle(hSnapshot);
        return false;
    }

    do {
        if (_wcsicmp(me32.szModule, moduleName.c_str()) == 0) {
            *baseAddress = (DWORD)me32.modBaseAddr;
            CloseHandle(hSnapshot);
            return true;
        }
    } while (Module32NextW(hSnapshot, &me32));

    fprintf(stderr, "[-] Module %ls not found in target process\n", moduleName.c_str());
    CloseHandle(hSnapshot);
    return false;
}

// ---------------------------------------------------------------------------
// Memory reading
// ---------------------------------------------------------------------------
bool ReadProcessMemoryAll(HANDLE hProcess, LPVOID lpBaseAddr, LPVOID lpBuffer, SIZE_T dwSize, SIZE_T* bytesRead) {
    SIZE_T totalRead = 0;
    BYTE* pBuffer = (BYTE*)lpBuffer;
    LPVOID pCurrent = lpBaseAddr;
    SIZE_T remaining = dwSize;

    while (remaining > 0) {
        SIZE_T chunkSize = remaining > 0x10000 ? 0x10000 : remaining;
        SIZE_T chunkRead = 0;

        if (!ReadProcessMemory(hProcess, pCurrent, pBuffer, chunkSize, &chunkRead)) {
            fprintf(stderr, "[-] ReadProcessMemory failed at 0x%p: %lu\n", pCurrent, GetLastError());
            return false;
        }

        if (chunkRead == 0) {
            fprintf(stderr, "[-] ReadProcessMemory returned 0 at 0x%p\n", pCurrent);
            return false;
        }

        totalRead += chunkRead;
        pCurrent = (BYTE*)pCurrent + chunkSize;
        pBuffer += chunkSize;
        remaining -= chunkSize;
    }

    if (bytesRead) *bytesRead = totalRead;
    return true;
}

// ---------------------------------------------------------------------------
// Pattern scanning (C-style, for use in hooks)
// ---------------------------------------------------------------------------
bool PatternScan(HANDLE hProcess, DWORD baseAddress, const SignaturePattern& sig, SIZE_T* rva) {
    if (sig.length == 0) return false;

    // Get module size
    SYSTEM_INFO sysInfo;
    GetSystemInfo(&sysInfo);
    SIZE_T moduleSize = (SIZE_T)(sysInfo.dwAllocationGranularity);

    // Get the module's actual size by reading the module's size from
    // the target process (PSAPI) or by estimating from the module info.
    // For simplicity, we read the module size from the process.
    MODULEINFO modInfo;
    if (!GetModuleInformation(hProcess, (HMODULE)baseAddress, &modInfo, sizeof(modInfo))) {
        // Fall back to system info granularity
        moduleSize = sysInfo.dwAllocationGranularity;
    } else {
        moduleSize = (SIZE_T)modInfo.SizeOfImage;
    }

    if (moduleSize == 0) return false;

    BYTE* moduleBase = (BYTE*)baseAddress;

    // Scan the module memory in chunks
    SIZE_T scanOffset = 0;
    while (scanOffset + sig.length <= moduleSize) {
        // Read a chunk of memory
        SIZE_T chunkSize = moduleSize - scanOffset > 0x10000 ? 0x10000 : moduleSize - scanOffset;
        std::vector<BYTE> chunk(chunkSize);
        SIZE_T bytesRead = 0;
        if (!ReadProcessMemoryAll(hProcess, moduleBase + scanOffset, chunk.data(), chunkSize, &bytesRead)) {
            return false;
        }

        // Compare against signature
        for (SIZE_T i = 0; i <= chunkSize - sig.length; i++) {
            bool match = true;
            for (int j = 0; j < sig.length; j++) {
                if (!sig.wildcard[j] && chunk[i + j] != sig.bytes[j]) {
                    match = false;
                    break;
                }
            }
            if (match) {
                // Found a match
                SIZE_T matchRVA = scanOffset + i;
                if (rva) *rva = matchRVA;
                return true;
            }
        }

        scanOffset += chunkSize;
    }

    return false;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
int wmain(int argc, wchar_t* argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Usage: %ls <pid> <module_name> \"<signature>\"\n", argv[0]);
        fprintf(stderr, "Example: %ls 1234 d3d9.dll \"8B 05 ?? ?? ?? ??\"\n", argv[0]);
        return 1;
    }

    DWORD pid = (DWORD)_wtol(argv[1]);
    std::wstring moduleName(argv[2]);
    SignaturePattern sig;
    if (!ParseSignature(std::string(argv[3]), sig)) {
        fprintf(stderr, "[-] Invalid signature: %ls\n", argv[3]);
        return 1;
    }

    // Open the target process
    HANDLE hProcess = OpenProcess(
        PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
        FALSE, pid);
    if (!hProcess) {
        fprintf(stderr, "[-] OpenProcess failed: %lu\n", GetLastError());
        return 1;
    }

    // Find the module base
    DWORD baseAddress = 0;
    if (!FindModuleBase(hProcess, moduleName, &baseAddress)) {
        CloseHandle(hProcess);
        return 1;
    }

    wprintf(L"[+] Module %ls base address: 0x%08X\n", moduleName.c_str(), baseAddress);

    // Scan for the signature
    wprintf(L"[+] Scanning %zu bytes for signature of %d bytes...\n", moduleSize, sig.length);
    SIZE_T rva = 0;
    bool found = PatternScan(hProcess, baseAddress, sig, &rva);

    if (found) {
        wprintf(L"[+] MATCH! RVA: 0x%08X\n", rva);
        wprintf(L"[+] VADDR: 0x%08X\n", baseAddress + rva);
        wprintf(L"[+] Use VADDR with MinHook: MH_CreateHook((void*)0x%08X, ...)\n", baseAddress + rva);
    } else {
        wprintf(L"[-] No match found\n");
    }

    CloseHandle(hProcess);
    return found ? 0 : 1;
}
