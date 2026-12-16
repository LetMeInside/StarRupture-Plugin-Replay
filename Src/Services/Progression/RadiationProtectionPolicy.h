/** Declares the unconditional monotonic policy for native radiation requests. */
#pragma once

#include <cstdint>

namespace Replay
{
/** Suppresses only native requests that would lower the current radiation level. */
class RadiationProtectionPolicy final
{
public:
    /** Returns true only when the requested value is lower than the current value. */
    static bool ShouldSuppressDecrease(std::int32_t currentLevel,
        std::int32_t requestedLevel) noexcept
    {
        return requestedLevel < currentLevel;
    }
};
}
