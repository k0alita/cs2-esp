#pragma once
#include <cmath>

struct Vector3 { float x, y, z; Vector3 operator+(const Vector3& o) const { return {x+o.x, y+o.y, z+o.z}; } };
struct Vector2 { float x, y; };

inline bool WorldToScreen(const Vector3& w, Vector2& out, const float* m, int sw, int sh) {
    float cx = w.x*m[0] + w.y*m[1] + w.z*m[2]  + m[3];
    float cy = w.x*m[4] + w.y*m[5] + w.z*m[6]  + m[7];
    float cw = w.x*m[12] + w.y*m[13] + w.z*m[14] + m[15];
    if (cw < 0.01f) return false;
    float nx = cx / cw, ny = cy / cw;
    out.x = (sw * 0.5f) * (nx + 1.0f);
    out.y = (sh * 0.5f) * (1.0f - ny);
    return true;
}