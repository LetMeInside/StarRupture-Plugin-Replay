/** Declares the existing local-player occupancy check for a registered facility. */
#pragma once

namespace SDK
{
    class UWorld;
}

namespace Replay
{
struct FacilityDefinition;

/** Expresses whether the current local pawn supplies usable occupancy evidence. */
enum class OccupancyResult
{
    Unknown,
    Outside,
    Inside
};

/** Acquires one local pawn and asks the selected facility to classify membership. */
class FacilityOccupancy final
{
public:
    /** Returns unknown when a supported single local player or membership is unavailable. */
    static OccupancyResult ReadLocalPlayer(SDK::UWorld* world, const FacilityDefinition& facility);
};
}
