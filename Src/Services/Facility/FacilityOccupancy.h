/** Declares bounded aggregate participant occupancy for a registered facility. */
#pragma once

#include <cstdint>
#include <vector>

namespace SDK
{
    class AActor;
    class AGameStateBase;
    class APlayerController;
    class APlayerState;
    class UWorld;
}

namespace Replay
{
struct FacilityDefinition;

/** Expresses whether a roster member has confirmed facility membership evidence. */
enum class OccupancyResult
{
    Unknown,
    Outside,
    Inside
};

/** Carries provider-owned identity and membership evidence for one current controller. */
struct ParticipantOccupancy
{
    std::uint64_t ParticipantIdentity = 0;
    std::uint64_t PawnIdentity = 0;
    OccupancyResult Classification = OccupancyResult::Unknown;
};

/** Represents a bounded world-owned roster and its aggregate facility membership. */
struct AggregateOccupancySnapshot
{
    bool RosterComplete = false;
    OccupancyResult Classification = OccupancyResult::Unknown;
    std::vector<ParticipantOccupancy> Participants{};
};

/** Acquires the authoritative world-owned controller collection for one facility sample. */
class FacilityOccupancy final
{
public:
    /** Returns Unknown for incomplete ownership, roster or participant readiness evidence. */
    static AggregateOccupancySnapshot ReadAggregate(
        SDK::UWorld* world, const FacilityDefinition& facility);

    /** Bounds traversal of native world collections and rejects oversized rosters. */
    static constexpr std::int32_t MaximumParticipants = 64;

private:
    /** Converts a validated native controller array into a complete participant snapshot. */
    static AggregateOccupancySnapshot ReadControllerRoster(SDK::UWorld* world,
        const FacilityDefinition& facility, SDK::AGameStateBase* gameState,
        const void* controllerArray, std::int32_t controllerCount);

    /** Reads one controller entry and adds resolved or Unknown membership to the snapshot. */
    static bool ReadParticipant(SDK::UWorld* world, const FacilityDefinition& facility,
        SDK::AGameStateBase* gameState, const void* controllerArray, std::int32_t index,
        std::vector<SDK::APlayerState*>& seenPlayerStates,
        AggregateOccupancySnapshot& snapshot, bool& unresolvedParticipant,
        bool& confirmedInside);

    /** Adds one ready current participant and its resolved or Unknown membership. */
    static bool AppendParticipant(SDK::UWorld* world, const FacilityDefinition& facility,
        SDK::AGameStateBase* gameState, SDK::APlayerController* controller,
        std::vector<SDK::APlayerState*>& seenPlayerStates,
        AggregateOccupancySnapshot& snapshot, bool& unresolvedParticipant,
        bool& confirmedInside);

    /** Cross-checks one controller against the same world's active PlayerState collection. */
    static bool IsCurrentParticipant(SDK::UWorld* world,
        const SDK::AGameStateBase* gameState, const SDK::APlayerController* controller);

    /** Validates a controller-owned actor through its current level. */
    static bool IsActorInWorld(const SDK::AActor* actor, SDK::UWorld* world);
};
}
