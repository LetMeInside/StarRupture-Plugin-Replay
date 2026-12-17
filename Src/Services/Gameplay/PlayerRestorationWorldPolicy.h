/** Defines which world may own transient player-restoration evidence. */
#pragma once

#include "Facilities/FE1/FE1FacilityBounds.h"
#include <cmath>
#include <cstdint>

namespace SDK
{
    class UWorld;
}

namespace Replay
{
/** Classifies the saved world destination independently of current pawn activity. */
enum class SavedFacilityDestination : std::uint8_t
{
    Unknown,
    Outside,
    Inside
};

inline SavedFacilityDestination ClassifySavedFacilityDestination(double x, double y, double z)
{
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
    {
        return SavedFacilityDestination::Unknown;
    }
    const bool inside = x >= FE1FacilityBounds::MinimumX && x < FE1FacilityBounds::MaximumX
        && y >= FE1FacilityBounds::MinimumY && y < FE1FacilityBounds::MaximumY
        && z >= FE1FacilityBounds::MinimumZ && z < FE1FacilityBounds::MaximumZ;
    return inside ? SavedFacilityDestination::Inside : SavedFacilityDestination::Outside;
}

inline bool NeedsFacilityRestorationProtection(SavedFacilityDestination destination, bool arrived)
{
    return destination == SavedFacilityDestination::Unknown
        || (destination == SavedFacilityDestination::Inside && !arrived);
}

/** Keeps a known outside save pending until its native transform has actually arrived. */
inline bool NeedsSavedPositionArrival(SavedFacilityDestination destination,
    bool savedPositionKnown, bool arrived)
{
    return destination == SavedFacilityDestination::Outside
        && savedPositionKnown && !arrived;
}

/** Confirms an observed arrival for a saved-inside destination. */
inline bool IsSavedFacilityArrival(SavedFacilityDestination destination, bool arrived)
{
    return destination == SavedFacilityDestination::Inside && arrived;
}

/** Prevents callbacks from replacing restoration state before the tracked world retires. */
class PlayerRestorationWorldPolicy final
{
public:
    /** Accepts a current world only when no world is tracked or it matches the tracked one. */
    static bool CanTrack(const SDK::UWorld* trackedWorld, const SDK::UWorld* candidateWorld)
    {
        return candidateWorld != nullptr
            && (trackedWorld == nullptr || trackedWorld == candidateWorld);
    }
};
}
