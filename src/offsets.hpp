#pragma once
#include <cstdint>

// Offsets de modulo: JSON proporcionado por el usuario el 2026-11-26 (sin validar build).
// Campos m_* conservados: no incluidos en ese JSON.
namespace offsets {
    constexpr uintptr_t dwEntityList            = 0x27145B0;
    constexpr uintptr_t dwLocalPlayerController = 0x2536300;
    constexpr uintptr_t dwViewMatrix            = 0x25643D0;

    constexpr uintptr_t m_hPlayerPawn           = 0x92C;   // CCSPlayerController
    constexpr uintptr_t m_iHealth               = 0x34C;   // C_BaseEntity
    constexpr uintptr_t m_iTeamNum              = 0x3E7;   // C_BaseEntity
    constexpr uintptr_t m_pGameSceneNode        = 0x330;   // C_BaseEntity
    constexpr uintptr_t m_vecAbsOrigin          = 0xC8;    // CGameSceneNode
    constexpr uintptr_t m_bDormant              = 0x103;   // CGameSceneNode
    constexpr uintptr_t m_iszPlayerName         = 0x6FC;   // CBasePlayerController
}