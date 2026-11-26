#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <array>

struct AimPoint { float x, y; uintptr_t id; };
struct AimMove { LONG x = 0, y = 0; };
struct AimGate {
    bool enabled, overlayEnabled, menuOpen, gameForeground, localAlive, fresh, keyHeld;
};
inline bool CanAim(const AimGate& gate) {
    return gate.enabled && gate.overlayEnabled && !gate.menuOpen && gate.gameForeground &&
        gate.localAlive && gate.fresh && gate.keyHeld;
}
inline int AimVirtualKey(int selection) {
    constexpr int keys[]{VK_LMENU, VK_RBUTTON, VK_LSHIFT, VK_XBUTTON1, VK_XBUTTON2};
    return keys[(std::clamp)(selection, 0, 4)];
}
inline float AimHeight(int mode, int point) {
    return mode == 1 || point == 0 ? 64.f : 48.f;
}
inline AimMove InstantAimMove(float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y) || std::hypot(x, y) <= 1.f) return {};
    return {static_cast<LONG>(std::lround((std::clamp)(x, -10000.f, 10000.f))),
        static_cast<LONG>(std::lround((std::clamp)(y, -10000.f, 10000.f)))};
}
class AutoFireTimer {
    ULONGLONG last_ = 0;
    bool fired_ = false;
public:
    bool Ready(ULONGLONG now, bool enabled, bool aligned, int interval) const {
        const auto delay = static_cast<ULONGLONG>((std::clamp)(interval, 50, 1000));
        return enabled && aligned && (!fired_ || (now >= last_ && now - last_ >= delay));
    }
    void MarkFired(ULONGLONG now) { last_ = now; fired_ = true; }
};
// Construct events for testing separately from their delivery to Windows.
inline UINT BuildAssistInput(AimMove move, bool fire, std::array<INPUT, 3>& inputs) {
    inputs = {};
    UINT count = 0;
    if (move.x || move.y) {
        inputs[count].type = INPUT_MOUSE;
        inputs[count].mi.dx = move.x; inputs[count].mi.dy = move.y;
        inputs[count++].mi.dwFlags = MOUSEEVENTF_MOVE;
    }
    if (fire) {
        inputs[count].type = INPUT_MOUSE;
        inputs[count++].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        inputs[count].type = INPUT_MOUSE;
        inputs[count++].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    }
    return count;
}
inline const AimPoint* ClosestAimPoint(const std::vector<AimPoint>& points,
    float centerX, float centerY, float radius) {
    if (!std::isfinite(radius) || radius <= 0.f) return nullptr;
    float best = radius * radius;
    const AimPoint* result = nullptr;
    for (const auto& point : points) {
        const float x = point.x - centerX, y = point.y - centerY;
        const float squared = x*x + y*y;
        if (std::isfinite(squared) && squared <= best) {
            if (result && squared == best) continue;
            best = squared;
            result = &point;
        }
    }
    return result;
}

// Pure controller: computes bounded relative movement, never sends input itself.
class AimStepper {
    uintptr_t target_ = 0;
    float remainderX_ = 0.f, remainderY_ = 0.f;
public:
    void Reset() { target_ = 0; remainderX_ = remainderY_ = 0.f; }
    AimMove Step(float x, float y, float intensity, float deltaTime, uintptr_t target) {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(intensity) ||
            !std::isfinite(deltaTime) || deltaTime <= 0.f || std::hypot(x, y) <= 2.f) {
            Reset();
            return {};
        }
        if (target != target_) { Reset(); target_ = target; }
        intensity = (std::clamp)(intensity, 1.f, 100.f);
        deltaTime = (std::clamp)(deltaTime, 0.f, .05f);
        const float alpha = 1.f - std::exp(-(2.f + intensity * .26f) * deltaTime);
        x *= alpha; y *= alpha;
        const float distance = std::hypot(x, y);
        const float maximum = 3.f + intensity * .47f;
        if (distance > maximum) { x *= maximum / distance; y *= maximum / distance; }
        x += remainderX_; y += remainderY_;
        const LONG dx = static_cast<LONG>(x), dy = static_cast<LONG>(y);
        remainderX_ = x - static_cast<float>(dx);
        remainderY_ = y - static_cast<float>(dy);
        return {dx, dy};
    }
};
