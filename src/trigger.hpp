#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>

// C_CSPlayerPawn::m_iIDEntIndex, a2x schema generated 2026-11-24.
// https://raw.githubusercontent.com/a2x/cs2-dumper/main/output/client_dll.hpp
// Existing offsets.hpp values are deliberately kept unchanged.
inline constexpr uintptr_t kCrosshairEntityOffset = 0x370C;

inline bool ValidCrosshairIndex(int index) { return index > 0 && index <= 0x7FFF; }
inline bool TriggerEnemy(int index, uintptr_t localPawn, uintptr_t targetPawn,
    int localTeam, int targetTeam, int health) {
    return ValidCrosshairIndex(index) && localPawn && targetPawn && localPawn != targetPawn &&
        (localTeam == 2 || localTeam == 3) && (targetTeam == 2 || targetTeam == 3) &&
        localTeam != targetTeam && health > 0 && health <= 100;
}

class TriggerDelay {
    uintptr_t target_ = 0;
    ULONGLONG since_ = 0;
public:
    void Reset() { target_ = 0; since_ = 0; }
    bool Ready(uintptr_t target, ULONGLONG now, int delay) {
        if (!target) { Reset(); return false; }
        if (target != target_ || now < since_) { target_ = target; since_ = now; }
        return now - since_ >= static_cast<ULONGLONG>((std::clamp)(delay, 0, 250));
    }
};
