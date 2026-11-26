#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <string>

inline std::wstring AppPath(const wchar_t* filename) {
    wchar_t executable[32768]{};
    const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
    if (!length || length >= 32768) return {};
    std::wstring path(executable, length);
    const auto slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return {};
    path.resize(slash + 1);
    return path + filename;
}

struct Settings {
    bool enabled = true;
    bool boxes = true;
    bool names = true;
    bool health = true;
    bool distance = false;
    bool diagnostics = false;
    bool aimEnabled = false;
    bool aimShowRadius = true;
    bool autoFire = false;
    int aimMode = 0; // 0 smooth, 1 instantaneous relative mouse correction
    int aimActivation = 0; // 0 hold key, 1 automatic while game is foreground
    int fireInterval = 150;
    float fireTolerance = 3.f;
    bool triggerEnabled = false;
    int triggerActivation = 1; // automatic while foreground, no aiming movement
    int triggerKey = 0;
    int triggerDelay = 20;
    int triggerInterval = 150;
    float aimIntensity = 25.f;
    float aimRadius = 160.f;
    int aimKey = 0; // left Alt, right mouse, left Shift, mouse 4, mouse 5
    int aimPoint = 1; // 0 estimated head, 1 estimated torso
    int teamMode = 0; // 0 enemies, 1 allies, 2 both
    float thickness = 1.5f;
    float textSize = 15.f;
    float maxDistance = 0.f; // meters; zero is unlimited
    float enemyColor[4]{1.f, .24f, .24f, .9f};
    float allyColor[4]{.31f, .63f, 1.f, .9f};
};

inline float IniNumber(const std::wstring& path, const wchar_t* key,
    float fallback, float low, float high) {
    wchar_t buffer[128]{};
    GetPrivateProfileStringW(L"overlay", key, L"", buffer, 128, path.c_str());
    wchar_t* end = nullptr;
    const float value = std::wcstof(buffer, &end);
    if (end == buffer || *end != L'\0' || !std::isfinite(value)) return fallback;
    return (std::clamp)(value, low, high);
}

inline Settings LoadSettings(const std::wstring& path = AppPath(L"cs2esp.ini")) {
    Settings s;
    if (path.empty()) return s;
    auto flag = [&](const wchar_t* key, bool fallback) {
        return IniNumber(path, key, fallback ? 1.f : 0.f, 0.f, 1.f) >= .5f;
    };
    s.enabled = flag(L"enabled", s.enabled);
    s.boxes = flag(L"boxes", s.boxes);
    s.names = flag(L"names", s.names);
    s.health = flag(L"health", s.health);
    s.distance = flag(L"distance", s.distance);
    s.diagnostics = flag(L"diagnostics", s.diagnostics);
    s.aimEnabled = flag(L"aim_enabled", false);
    s.aimShowRadius = flag(L"aim_show_radius", true);
    s.autoFire = flag(L"auto_fire", false);
    s.aimMode = static_cast<int>(IniNumber(path, L"aim_mode", 0.f, 0.f, 1.f));
    s.aimActivation = static_cast<int>(IniNumber(path, L"aim_activation", 0.f, 0.f, 1.f));
    s.fireInterval = static_cast<int>(IniNumber(path, L"fire_interval", 150.f, 50.f, 1000.f));
    s.fireTolerance = IniNumber(path, L"fire_tolerance", 3.f, 1.f, 10.f);
    s.triggerEnabled = flag(L"trigger_enabled", false);
    s.triggerActivation = static_cast<int>(IniNumber(path, L"trigger_activation", 1.f, 0.f, 1.f));
    s.triggerKey = static_cast<int>(IniNumber(path, L"trigger_key", 0.f, 0.f, 4.f));
    s.triggerDelay = static_cast<int>(IniNumber(path, L"trigger_delay", 20.f, 0.f, 250.f));
    s.triggerInterval = static_cast<int>(IniNumber(path, L"trigger_interval", 150.f, 50.f, 1000.f));
    s.aimIntensity = IniNumber(path, L"aim_intensity", 25.f, 1.f, 100.f);
    s.aimRadius = IniNumber(path, L"aim_radius", 160.f, 30.f, 500.f);
    s.aimKey = static_cast<int>(IniNumber(path, L"aim_key", 0.f, 0.f, 4.f));
    s.aimPoint = static_cast<int>(IniNumber(path, L"aim_point", 1.f, 0.f, 1.f));
    s.teamMode = static_cast<int>(IniNumber(path, L"teams", 0.f, 0.f, 2.f));
    s.thickness = IniNumber(path, L"thickness", s.thickness, 1.f, 5.f);
    s.textSize = IniNumber(path, L"text_size", s.textSize, 10.f, 26.f);
    s.maxDistance = IniNumber(path, L"max_distance", 0.f, 0.f, 500.f);
    for (int i = 0; i < 4; ++i) {
        const auto suffix = std::to_wstring(i);
        s.enemyColor[i] = IniNumber(path, (L"enemy_" + suffix).c_str(), s.enemyColor[i], 0.f, 1.f);
        s.allyColor[i] = IniNumber(path, (L"ally_" + suffix).c_str(), s.allyColor[i], 0.f, 1.f);
    }
    return s;
}

inline bool SaveSettings(const Settings& s, const std::wstring& path = AppPath(L"cs2esp.ini")) {
    if (path.empty()) return false;
    const auto temporary = path + L".tmp";
    bool success = true;
    auto put = [&](const wchar_t* key, float value) {
        if (!WritePrivateProfileStringW(L"overlay", key, std::to_wstring(value).c_str(),
            temporary.c_str())) success = false;
    };
    put(L"enabled", s.enabled ? 1.f : 0.f);
    put(L"boxes", s.boxes ? 1.f : 0.f);
    put(L"names", s.names ? 1.f : 0.f);
    put(L"health", s.health ? 1.f : 0.f);
    put(L"distance", s.distance ? 1.f : 0.f);
    put(L"diagnostics", s.diagnostics ? 1.f : 0.f);
    put(L"aim_enabled", s.aimEnabled ? 1.f : 0.f);
    put(L"aim_show_radius", s.aimShowRadius ? 1.f : 0.f);
    put(L"auto_fire", s.autoFire ? 1.f : 0.f);
    put(L"aim_mode", static_cast<float>(s.aimMode));
    put(L"aim_activation", static_cast<float>(s.aimActivation));
    put(L"fire_interval", static_cast<float>(s.fireInterval));
    put(L"fire_tolerance", s.fireTolerance);
    put(L"trigger_enabled", s.triggerEnabled ? 1.f : 0.f);
    put(L"trigger_activation", static_cast<float>(s.triggerActivation));
    put(L"trigger_key", static_cast<float>(s.triggerKey));
    put(L"trigger_delay", static_cast<float>(s.triggerDelay));
    put(L"trigger_interval", static_cast<float>(s.triggerInterval));
    put(L"aim_intensity", s.aimIntensity);
    put(L"aim_radius", s.aimRadius);
    put(L"aim_key", static_cast<float>(s.aimKey));
    put(L"aim_point", static_cast<float>(s.aimPoint));
    put(L"teams", static_cast<float>(s.teamMode));
    put(L"thickness", s.thickness);
    put(L"text_size", s.textSize);
    put(L"max_distance", s.maxDistance);
    for (int i = 0; i < 4; ++i) {
        const auto suffix = std::to_wstring(i);
        put((L"enemy_" + suffix).c_str(), s.enemyColor[i]);
        put((L"ally_" + suffix).c_str(), s.allyColor[i]);
    }
    if (!success) { DeleteFileW(temporary.c_str()); return false; }
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, temporary.c_str());
    if (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temporary.c_str());
    return false;
}

inline bool PassTeamFilter(int team, int localTeam, int mode) {
    if (team != 2 && team != 3) return false;
    if (mode == 2) return true;
    if (localTeam != 2 && localTeam != 3) return false;
    return mode == 1 ? team == localTeam : team != localTeam;
}
