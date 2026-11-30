#pragma once
#include <algorithm>
#include <cmath>
#include <optional>

namespace perlite::gameplay {
    template<class Solid>
    std::optional<double> ItemLanding(double oldY, double newY, Solid&& solid) {
        if (newY >= oldY) return std::nullopt;
        const int first = static_cast<int>(std::ceil(oldY)) - 1;
        const int last = static_cast<int>(std::floor(newY));
        for (int y = first; y >= last; --y)
            if (solid(y)) return static_cast<double>(y + 1);
        return std::nullopt;
    }
    inline bool SprintIntent(bool previous, bool start, bool stop, bool level, bool moving) {
        return !stop && (start || level || (previous && moving));
    }
    inline bool CanSprint(int food, int gameMode, bool dead, bool sneaking, bool swimming) {
        return !dead && (!sneaking || swimming) && (gameMode == 1 || gameMode == 6 || food > 6);
    }
    inline float MovementSpeed(bool sprinting, int speedLevel, int slownessLevel) {
        const float speed = 0.1f * (sprinting ? 1.3f : 1.0f);
        return speed * (1.0f + 0.2f * std::max(0, speedLevel)) *
               std::max(0.0f, 1.0f - 0.15f * std::max(0, slownessLevel));
    }
}
