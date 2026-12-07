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

/** Carries current world, participant, pawn and ASC evidence for one bounded sample. */
struct VacancyMembershipEvidence
{
    std::uint64_t WorldLoadIdentity = 0;
    std::uint64_t ParticipantIdentity = 0;
    std::uint64_t PawnIdentity = 0;
    std::uint64_t AbilitySystemIdentity = 0;
};

/** Applies facility-independent replay completion and vacancy transitions. */
class FacilityVacancyLifecycle final
{
public:
    /** Starts a fresh ephemeral lifetime for a newly loaded authoritative world. */
    static void BeginWorld(FacilityRuntimeState& state, SDK::UWorld* world);

    /** Applies one participant sample and starts timing only after observed entry and departure. */
    static void ObserveMembership(FacilityRuntimeState& state, SDK::UWorld* world,
        OccupancyResult occupancy, const VacancyMembershipEvidence& evidence,
        double gameplaySeconds);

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

    /** Cancels timing and preserves departure qualification only for the same participant. */
    static void ObserveUnknownMembership(FacilityRuntimeState& state,
        const VacancyMembershipEvidence& evidence);

    /** Records entry and clears any prior vacancy qualification. */
    static void ObserveInsideMembership(FacilityRuntimeState& state,
        const VacancyMembershipEvidence& evidence);

    /** Recognizes direct departure or safely restarts timing after Unknown. */
    static void ObserveOutsideMembership(FacilityRuntimeState& state,
        const VacancyMembershipEvidence& evidence, double gameplaySeconds);

    /** Cancels the old participant's qualification and records the replacement as a baseline. */
    static void ResetForParticipantReplacement(FacilityRuntimeState& state,
        const VacancyMembershipEvidence& evidence);

    /** Requires current load and nonzero participant, pawn and ASC identities. */
    static bool HasCurrentMembershipEvidence(const FacilityRuntimeState& state,
        const VacancyMembershipEvidence& evidence);

    static std::uint64_t _nextIdentity;
};
}
