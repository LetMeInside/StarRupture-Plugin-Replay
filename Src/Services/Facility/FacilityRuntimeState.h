/** Stores one facility's current load admission and borrowed gameplay evidence. */
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace SDK
{
    class UWorld;
    class ULevel;
}

namespace Replay
{
/** Owns copied GUID observations and world-keyed guards for one registered facility.
 * World and level references are borrowed and validated by their existing consumers.
 */
struct FacilityRuntimeState
{
    bool SaveLoadRearmPending = false;
    bool ResetBatchAttempted = false;
    bool ResetBatchApplied = false;
    bool RuntimeEvaluationQueued = false;
    bool FinaleReplayAttempted = false;
    bool FinaleReplayPrepared = false;
    bool FinaleActorEvaluationQueued = false;
    std::uint8_t FinaleChildTimelineMask = 0;
    std::int32_t FinaleRadiationBefore = -1;
    SDK::UWorld* PendingRearmWorld = nullptr;
    SDK::UWorld* EligibleWorld = nullptr;
    SDK::UWorld* ResetBatchWorld = nullptr;
    SDK::UWorld* FinaleReplayWorld = nullptr;
    SDK::ULevel* FinaleReplayLevel = nullptr;
    std::uint8_t FinaleActorBeginPlayMask = 0;
    std::vector<std::array<std::uint32_t, 4>> ObservedSpawnerGuids{};
    std::vector<std::array<std::uint32_t, 4>> ResetSpawnerGuids{};
};
}
