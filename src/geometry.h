// Pure helpers for minimap placement; game.cpp/overlay.cpp feed them game memory and screen coordinates.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

// Floor of a height, as the minimap marker code picks it (0xa15859): the floor table at uIdMap00 +0x6e8
// has 0x20-byte entries, +0 id (0xffff ends the list), +8 base height; the floor is the last one whose
// next floor starts at or below the height.
static const int kFloorEntry = 0x20, kMaxFloors = 8;
inline int floor_for_height(const unsigned char *table, float y) {
    int i = 0;
    for (; i < kMaxFloors; i++) {
        const unsigned char *next = table + (i + 1) * kFloorEntry;
        int32_t id;
        float base;
        memcpy(&id, next, 4);
        memcpy(&base, next + 8, 4);
        if ((id == 0xffff && i < 7) || base > y)
            break;
    }
    return i;
}

// Keeps (x, y) inside the rectangle shrunk by margin. Returns true when the point was outside.
inline bool clamp_to_rect(float &x, float &y, float left, float top, float right, float bottom, float margin) {
    float l = left + margin, t = top + margin, r = right - margin, b = bottom - margin;
    if (x >= l && x <= r && y >= t && y <= b)
        return false;
    float cx = (l + r) / 2, cy = (t + b) / 2, dx = x - cx, dy = y - cy;
    // Scale the direction from the center so the point lands on the nearest edge it crosses.
    float sx = dx ? ((dx > 0 ? r : l) - cx) / dx : INFINITY, sy = dy ? ((dy > 0 ? b : t) - cy) / dy : INFINITY;
    float s = sx < sy ? sx : sy;
    x = cx + dx * s;
    y = cy + dy * s;
    return true;
}
// Horizontal facing of a rotation quaternion (x, y, z, w): the local +Z axis turned, as (x, z) world components.
inline void facing_xz(float qx, float qy, float qz, float qw, float &fx, float &fz) {
    fx = 2 * (qx * qz + qw * qy);
    fz = 1 - 2 * (qx * qx + qy * qy);
}
// The game's camera (sCamera viewport, 0x45f3d0) multiplies its view matrix by its projection, row-major, for row
// vectors: clip = (x, y, z, 1) * m. A world point to its place across the 3D view (0..1, y down); false behind the camera.
inline void multiply4(const float a[16], const float b[16], float out[16]) {
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            out[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] + a[r * 4 + 3] * b[12 + c];
}
inline bool project_view(const float m[16], float wx, float wy, float wz, float &x, float &y) {
    float cx = wx * m[0] + wy * m[4] + wz * m[8] + m[12], cy = wx * m[1] + wy * m[5] + wz * m[9] + m[13];
    float cw = wx * m[3] + wy * m[7] + wz * m[11] + m[15];
    if (!(cw > 1e-3f))
        return false;
    x = cx / cw * .5f + .5f;
    y = .5f - cy / cw * .5f;
    return true;
}
// Where a marker's label starts: right of the marker (gap from its center) when it fits before the minimap's right
// edge, else left of it when that fits after the left edge, else right anyway (the clip cuts it).
inline float label_x(float markerX, float gap, float width, float left, float right) {
    float rightX = markerX + gap, leftX = markerX - gap - width;
    if (rightX + width <= right)
        return rightX;
    return leftX >= left ? leftX : rightX;
}

// Game-view close-up: 1 at `from` meters and beyond, rising linearly to `most` at 0 m.
inline float zoom_scale(float meters, float from, float most) {
    return meters >= from || from <= 0 ? 1 : 1 + (most - 1) * (1 - meters / from);
}
// A marker on another floor than the player: hidden, faded, or shown like this floor's (INI 0, 1, 2).
enum FloorMode : uint8_t { FloorHidden, FloorFaded, FloorShown };
// Alpha a marker is drawn with: 0xff on this floor, otherwise by its floor mode (0 = not drawn).
inline unsigned floor_alpha(bool otherFloor, FloorMode mode, unsigned faded) {
    return !otherFloor || mode == FloorShown ? 0xff : mode == FloorFaded ? faded : 0;
}
