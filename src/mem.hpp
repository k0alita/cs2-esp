#pragma once
#include <windows.h>
#include <TlHelp32.h>
#include <string>
#include <cstdint>
#include <atomic>

class Memory {
public:
    HANDLE   hProcess = nullptr;
    uintptr_t base    = 0;
    mutable std::atomic<unsigned long long> reads{0};
    mutable std::atomic<unsigned long long> failedReads{0};

    void Detach() {
        if (hProcess) CloseHandle(hProcess);
        hProcess = nullptr;
        base = 0;
    }

    bool Attach(const wchar_t* name) {
        Detach();
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return false;
        PROCESSENTRY32W pe{ sizeof(pe) };
        for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
            if (_wcsicmp(pe.szExeFile, name) == 0) {
                hProcess = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pe.th32ProcessID);
                break;
            }
        }
        CloseHandle(snap);
        if (!hProcess) return false;
        base = GetModuleBase(L"client.dll");
        if (!base) Detach();
        return base != 0;
    }

    uintptr_t GetModuleBase(const wchar_t* mod) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetProcessId(hProcess));
        if (snap == INVALID_HANDLE_VALUE) return 0;
        MODULEENTRY32W me{ sizeof(me) };
        uintptr_t out = 0;
        for (BOOL ok = Module32FirstW(snap, &me); ok; ok = Module32NextW(snap, &me))
            if (_wcsicmp(me.szModule, mod) == 0) { out = reinterpret_cast<uintptr_t>(me.modBaseAddr); break; }
        CloseHandle(snap);
        return out;
    }

    bool ReadBuffer(uintptr_t addr, void* out, size_t size) const {
        SIZE_T bytes = 0;
        const BOOL ok = ReadProcessMemory(hProcess, reinterpret_cast<LPCVOID>(addr), out, size, &bytes);
        const DWORD error = ok ? ERROR_PARTIAL_COPY : GetLastError();
        reads.fetch_add(1, std::memory_order_relaxed);
        if (ok && bytes == size) return true;
        failedReads.fetch_add(1, std::memory_order_relaxed);
        SetLastError(error);
        return false;
    }

    template <typename T> T Read(uintptr_t addr) const {
        T v{};
        if (!ReadBuffer(addr, &v, sizeof(T))) return T{};
        return v;
    }
};
