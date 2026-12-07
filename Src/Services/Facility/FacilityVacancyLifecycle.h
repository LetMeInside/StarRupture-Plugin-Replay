/** Owns ephemeral occupancy qualification and regeneration cooldown state for one facility load. */
#pragma once

#include <cstdint>

namespace SDK
{
    class UWorld;
}

namespace Replay
{
struct FacilityRuntimeState;
enum class OccupancyResult;

/** Carries the world and cooldown identities required to reject stale admission work. */
struct RegenerationCooldownTicket
{
    SDK::UWorld* World = nullptr;
    std::uint64_t WorldLoadIdentity = 0;
    std::uint64_t CooldownIdentity = 0;
};

/** Carries the aggregate roster and membership result for one authoritative sample. */
struct AggregateOccupancyEvidence
{
    std::uint64_t WorldLoadIdentity = 0;
    bool RosterComplete = false;
    OccupancyResult Classification{};
};

/** Applies facility-independent replay completion and vacancy transitions. */
class FacilityVacancyLifecycle final
{
public:
    /** Starts a fresh ephemeral lifetime for a newly loaded authoritative world. */
    static void BeginWorld(FacilityRuntimeState& state, SDK::UWorld* world);

    /** Applies aggregate occupancy and starts one cooldown after qualified completion and departure. */
    static void ObserveAggregateOccupancy(FacilityRuntimeState& state, SDK::UWorld* world,
        const AggregateOccupancyEvidence& evidence, double gameplaySeconds);

    /** Records exact local completion for the current regeneration attempt. */
    static bool MarkCycleComplete(FacilityRuntimeState& state, SDK::UWorld* world,
        std::uint64_t attemptIdentity);

    /** Creates a distinct attempt identity after a coordinator admission begins. */
    static std::uint64_t BeginAttempt(FacilityRuntimeState& state, SDK::UWorld* world);

    /** Assigns a request identity before posting one potentially droppable continuation. */
    static std::uint64_t BeginContinuation(FacilityRuntimeState& state);

    /** Assigns a separate identity to one prepared-finale resident continuation. */
    static std::uint64_t BeginFinaleContinuation(FacilityRuntimeState& state);

    /** Allocates identity for one prepared finale handoff independent of its queue ticket. */
    static std::uint64_t BeginFinaleHandoff(FacilityRuntimeState& state);

    /** Advances the native gameplay cooldown and retains expiry until successful regeneration. */
    static void AdvanceRegenerationCooldown(FacilityRuntimeState& state, SDK::UWorld* world,
        double gameplaySeconds);

    /** Issues one attempt ticket when cooldown expired and current aggregate occupancy is Outside. */
    static bool TakeCooldownAdmissionOpportunity(FacilityRuntimeState& state,
        SDK::UWorld* world, RegenerationCooldownTicket* ticket);

    /** Allows a fresh admission attempt after relevant cells naturally unload. */
    static void AllowCooldownAdmissionRetry(FacilityRuntimeState& state);

    /** Retires the prior completion cooldown after a regeneration branch succeeds. */
    static void RetireRegenerationCooldown(FacilityRuntimeState& state);

    /** Invalidates timing after a clock discontinuity and requires a new occupancy sample. */
    static void InvalidateClock(FacilityRuntimeState& state);

    /** Invalidates only current occupancy evidence after roster or readiness transitions. */
    static void InvalidateOccupancy(FacilityRuntimeState& state);

    /** Cancels live vacancy work for the matching world without inventing a departure. */
    static void EndWorld(FacilityRuntimeState& state, SDK::UWorld* world);

    /** Checks that delayed work still belongs to the current world and cooldown. */
    static bool IsCurrentTicket(const FacilityRuntimeState& state,
        const RegenerationCooldownTicket& ticket);

private:
    /** Produces a process-local identity that is never serialized. */
    static std::uint64_t NextIdentity();

    /** Starts one full 3,600-second cooldown after qualified departure. */
    static void StartRegenerationCooldown(FacilityRuntimeState& state,
        double gameplaySeconds);

    /** Marks occupancy unresolved without changing same-cycle or cooldown qualification. */
    static void ObserveUnknownOccupancy(FacilityRuntimeState& state);

    /** Records entry and clears any prior vacancy qualification. */
    static void ObserveInsideOccupancy(FacilityRuntimeState& state);

    /** Associates a newly observed aggregate departure with the matching pending completion. */
    static void MarkPendingCompletionDeparture(FacilityRuntimeState& state);

    /** Qualifies departure after Inside or a resolved Unknown interval and starts at most one cooldown. */
    static void ObserveOutsideOccupancy(FacilityRuntimeState& state, double gameplaySeconds);

    static std::uint64_t _nextIdentity;
};
}
