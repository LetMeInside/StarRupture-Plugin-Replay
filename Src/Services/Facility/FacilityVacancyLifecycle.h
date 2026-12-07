/** Owns ephemeral completion and continuous-vacancy state for one facility load. */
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

/** Carries the world and interval identities required to reject stale expiry work. */
struct VacancyDeadlineTicket
{
    SDK::UWorld* World = nullptr;
    std::uint64_t WorldLoadIdentity = 0;
    std::uint64_t VacancyIntervalIdentity = 0;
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

    /** Applies aggregate occupancy and starts timing only after qualified completion and departure. */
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

    /** Expires an armed deadline once and returns its immutable callback ticket. */
    static bool ConsumeExpiredDeadline(FacilityRuntimeState& state, SDK::UWorld* world,
        double gameplaySeconds, VacancyDeadlineTicket* ticket);

    /** Invalidates timing after a clock discontinuity and requires a new occupancy sample. */
    static void InvalidateClock(FacilityRuntimeState& state);

    /** Cancels elapsed vacancy time after external roster or readiness invalidation. */
    static void InvalidateOccupancy(FacilityRuntimeState& state);

    /** Cancels live vacancy work for the matching world without inventing a departure. */
    static void EndWorld(FacilityRuntimeState& state, SDK::UWorld* world);

    /** Checks that delayed work still belongs to the current world and interval. */
    static bool IsCurrentTicket(const FacilityRuntimeState& state,
        const VacancyDeadlineTicket& ticket);

private:
    /** Produces a process-local identity that is never serialized. */
    static std::uint64_t NextIdentity();

    /** Starts one full 3,600-second interval for completed, currently known vacancy. */
    static void StartVacancyInterval(FacilityRuntimeState& state,
        double gameplaySeconds);

    /** Cancels timing while retaining same-cycle aggregate entry and departure evidence. */
    static void ObserveUnknownOccupancy(FacilityRuntimeState& state);

    /** Records entry and clears any prior vacancy qualification. */
    static void ObserveInsideOccupancy(FacilityRuntimeState& state);

    /** Recognizes direct departure or safely restarts timing after Unknown. */
    static void ObserveOutsideOccupancy(FacilityRuntimeState& state, double gameplaySeconds);

    static std::uint64_t _nextIdentity;
};
}
