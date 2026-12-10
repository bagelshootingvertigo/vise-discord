// Coarse Leonida region from XY world coordinates.
// Bounds and regions copied from VISE plugins/vise-menu/src/leonida_landmarks.hpp (MIT, letilav0/VISE).
#pragma once

#include <cmath>

namespace vise_discord {

inline const char* classify_region(float x, float y) noexcept
{
    constexpr float kMinX = -10156.0f, kMaxX = 4712.0f;
    constexpr float kMinY = -8574.0f, kMaxY = 10742.0f;
    if (!std::isfinite(x) || !std::isfinite(y) || x < kMinX || x > kMaxX || y < kMinY || y > kMaxY)
        return "Leonida";
    if ((y <= -4500.0f && x >= -4500.0f) || (x >= 0.0f && y >= -4500.0f && y <= 2500.0f))
        return "Vice Beach / Keys";
    if (y < -2200.0f)
        return "South Coast";
    if (x <= -5600.0f)
        return "Port Gellhorn";
    if (y >= 2400.0f)
        return "Leonida Highlands";
    return "Vice City";
}

} // namespace vise_discord
