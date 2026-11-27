#pragma once
#include <algorithm>
#include <cstdint>

class MapFade {
public:
    static constexpr int durationMs = 180;

    int update(uint32_t now, bool show, bool immediate = false) {
        const int elapsed = static_cast<int>(std::min(now - lastTick, uint32_t(durationMs)));
        if (!show)
            opacity = 0;
        else if (immediate)
            opacity = durationMs;
        else if (shown)
            opacity = std::min(opacity + elapsed, durationMs);
        lastTick = now;
        shown = show;
        return opacity;
    }

private:
    uint32_t lastTick = 0;
    int opacity = 0;
    bool shown = false;
};
