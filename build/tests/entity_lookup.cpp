#include "../../src/main.cpp"
#include <array>

int main() {
    Log("selftest entity lookup started");
    // ReadProcessMemory reads this test process only; no game is opened.
    g_mem.hProcess = GetCurrentProcess();
    std::array<uintptr_t, 66> list{};
    std::array<uintptr_t, 512 * 14> chunk0{};
    std::array<uintptr_t, 512 * 14> chunk1{};
    int first = 1, middle = 2, last = 3, next = 4;
    chunk0[1 * 14] = reinterpret_cast<uintptr_t>(&first);
    chunk0[37 * 14] = reinterpret_cast<uintptr_t>(&middle);
    chunk0[511 * 14] = reinterpret_cast<uintptr_t>(&last);
    chunk1[0] = reinterpret_cast<uintptr_t>(&next);
    list[2] = reinterpret_cast<uintptr_t>(chunk0.data());
    list[3] = reinterpret_cast<uintptr_t>(chunk1.data());
    uintptr_t listPointer = reinterpret_cast<uintptr_t>(list.data());
    g_mem.base = reinterpret_cast<uintptr_t>(&listPointer) - offsets::dwEntityList;
    const bool ok =
        GetEntityFromHandle(1) == reinterpret_cast<uintptr_t>(&first) &&
        GetEntityFromHandle(37) == reinterpret_cast<uintptr_t>(&middle) &&
        GetEntityFromHandle((9u << 15) | 37u) == reinterpret_cast<uintptr_t>(&middle) &&
        GetEntityFromHandle(511) == reinterpret_cast<uintptr_t>(&last) &&
        GetEntityFromHandle(512) == reinterpret_cast<uintptr_t>(&next) &&
        GetEntityFromHandle(1024) == 0 &&
        GetEntityFromHandle(0) == 0 &&
        GetEntityFromHandle(UINT32_MAX) == 0;
    puts(ok ? "PASS: entity stride, chunk boundaries, handle mask and invalid handles"
            : "FAIL: entity lookup regression");
    return ok ? 0 : 1;
}
