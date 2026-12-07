/** Implements facility-neutral vacancy transitions and deadline ownership. */
#include "FacilityVacancyLifecycle.h"

#include "FacilityOccupancy.h"
#include "FacilityRuntimeState.h"
#include <cmath>

#include "plugin_helpers.h"

namespace Replay
{
std::uint64_t FacilityVacancyLifecycle::_nextIdentity = 1;

/** Produces a process-local identity that is never serialized. */
std::uint64_t FacilityVacancyLifecycle::NextIdentity()
{
    ++_nextIdentity;
    if (_nextIdentity == 0)
    {
        ++_nextIdentity;
    }
    return _nextIdentity;
}

/** Starts a fresh ephemeral lifetime for a newly loaded authoritative world. */
void FacilityVacancyLifecycle::BeginWorld(FacilityRuntimeState& state, SDK::UWorld* world)
{
    state.WorldLoadIdentity = NextIdentity();
    state.VacancyWorld = world;
    state.VacancyIntervalIdentity = 0;
    state.VacancyStartUnpausedSeconds = 0.0;
    state.VacancyDeadlineArmed = false;
    state.VacancyAdmissionWaitingForCells = false;
    state.VacancyEligible = false;
    state.ResetCellResidencyKnown = false;
    state.ResetRelevantCellsResident = false;
    state.VacancyObservationActive = false;
    state.VacancyOccupancyKnown = false;
    state.VacancyOccupied = false;
    state.VacancyCycleComplete = false;
    state.VacancyEntryObserved = false;
    state.VacancyDepartureQualified = false;
    state.VacancyFailureLatched = false;
    state.RegenerationAttemptIdentity = 0;
    state.IncompleteReplayRestorationFailed = false;
    state.ResetBatchMutationStarted = false;
    state.PreparedFinaleHandoffIdentity = 0;
    state.FinaleReplayHandoffRetired = false;
    state.QueuedContinuationIdentity = 0;
    state.FinaleContinuationIdentity = 0;
    state.VacancyParticipantIdentity = 0;
    state.VacancyPawnIdentity = 0;
    state.VacancyAbilitySystemIdentity = 0;
    state.PendingLocalCompletionWorldLoadIdentity = 0;
    state.PendingLocalCompletionAttemptIdentity = 0;
    state.LocalCompletionPriorWorldLoadIdentity = 0;
    state.LocalCompletionPriorAttemptIdentity = 0;
    state.PendingCompletionPriorRecordKnown = false;
    state.LocalCompletionPriorGlobalCompletionKnown = false;
    state.LocalCompletionPriorRecordKnown = false;
}

/** Applies one participant sample and starts timing only after observed entry and departure. */
void FacilityVacancyLifecycle::ObserveMembership(FacilityRuntimeState& state,
    SDK::UWorld* world, OccupancyResult occupancy,
    const VacancyMembershipEvidence& evidence, double gameplaySeconds)
{
    if (world == nullptr || state.VacancyWorld != world || state.WorldLoadIdentity == 0)
    {
        return;
    }
    if (evidence.WorldLoadIdentity != state.WorldLoadIdentity)
    {
        return;
    }

    if (occupancy == OccupancyResult::Unknown || !HasCurrentMembershipEvidence(state, evidence))
    {
        ObserveUnknownMembership(state, evidence);
        return;
    }

    if (occupancy == OccupancyResult::Inside)
    {
        ObserveInsideMembership(state, evidence);
        return;
    }

    ObserveOutsideMembership(state, evidence, gameplaySeconds);
}

/** Cancels timing and preserves departure qualification only for the same participant. */
void FacilityVacancyLifecycle::ObserveUnknownMembership(FacilityRuntimeState& state,
    const VacancyMembershipEvidence& evidence)
{
    const bool preserveVacancyEvidence = (state.VacancyEntryObserved
        || state.VacancyDepartureQualified)
        && evidence.ParticipantIdentity != 0
        && evidence.ParticipantIdentity == state.VacancyParticipantIdentity;
    const bool logTransition = state.VacancyObservationActive || state.VacancyDeadlineArmed
        || state.VacancyEligible;
    state.VacancyOccupancyKnown = false;
    state.VacancyObservationActive = false;
    state.VacancyOccupied = false;
    state.VacancyDeadlineArmed = false;
    state.VacancyAdmissionWaitingForCells = false;
    state.VacancyEligible = false;
    state.VacancyEntryObserved = preserveVacancyEvidence && state.VacancyEntryObserved;
    state.VacancyDepartureQualified = preserveVacancyEvidence
        && state.VacancyDepartureQualified;
    if (!preserveVacancyEvidence)
    {
        state.VacancyParticipantIdentity = 0;
        state.VacancyPawnIdentity = 0;
        state.VacancyAbilitySystemIdentity = 0;
    }

    if (logTransition)
    {
        LOG_INFO("Replay: FE occupancy became unknown; vacancy qualification cancelled; requalification requires a fresh interval");
    }
}

/** Records entry and clears any prior vacancy qualification. */
void FacilityVacancyLifecycle::ObserveInsideMembership(FacilityRuntimeState& state,
    const VacancyMembershipEvidence& evidence)
{
    if (!state.VacancyOccupancyKnown || !state.VacancyOccupied)
    {
        LOG_INFO("Replay: confirmed FE1 local participant entry; vacancy interval cancelled world-load=%llu",
            static_cast<unsigned long long>(state.WorldLoadIdentity));
    }

    state.VacancyOccupancyKnown = true;
    state.VacancyObservationActive = true;
    state.VacancyOccupied = true;
    state.VacancyParticipantIdentity = evidence.ParticipantIdentity;
    state.VacancyPawnIdentity = evidence.PawnIdentity;
    state.VacancyAbilitySystemIdentity = evidence.AbilitySystemIdentity;
    state.VacancyEntryObserved = true;
    state.VacancyDepartureQualified = false;
    state.VacancyDeadlineArmed = false;
    state.VacancyAdmissionWaitingForCells = false;
    state.VacancyEligible = false;
}

/** Recognizes direct departure or safely restarts timing after Unknown. */
void FacilityVacancyLifecycle::ObserveOutsideMembership(FacilityRuntimeState& state,
    const VacancyMembershipEvidence& evidence, double gameplaySeconds)
{
    const bool participantChanged = state.VacancyParticipantIdentity != 0
        && evidence.ParticipantIdentity != state.VacancyParticipantIdentity;
    if (participantChanged)
    {
        ResetForParticipantReplacement(state, evidence);
        return;
    }

    const bool sameParticipant = evidence.ParticipantIdentity == state.VacancyParticipantIdentity;
    const bool directDeparture = state.VacancyOccupancyKnown && state.VacancyOccupied
        && sameParticipant && evidence.PawnIdentity == state.VacancyPawnIdentity
        && evidence.AbilitySystemIdentity == state.VacancyAbilitySystemIdentity;
    const bool vacancyRestored = !state.VacancyOccupancyKnown && sameParticipant
        && (state.VacancyEntryObserved || state.VacancyDepartureQualified);
    state.VacancyOccupancyKnown = true;
    state.VacancyObservationActive = true;
    state.VacancyOccupied = false;
    state.VacancyParticipantIdentity = evidence.ParticipantIdentity;
    state.VacancyPawnIdentity = evidence.PawnIdentity;
    state.VacancyAbilitySystemIdentity = evidence.AbilitySystemIdentity;

    if (directDeparture)
    {
        state.VacancyEntryObserved = false;
        state.VacancyDepartureQualified = true;
        LOG_INFO("Replay: confirmed FE1 local participant departure world-load=%llu",
            static_cast<unsigned long long>(state.WorldLoadIdentity));
    }
    else if (vacancyRestored)
    {
        state.VacancyEntryObserved = false;
        state.VacancyDepartureQualified = true;
        LOG_INFO("Replay: FE1 vacancy observation restored; a fresh interval starts at verified Outside");
    }
    else if (!state.VacancyDepartureQualified)
    {
        return;
    }

    if (!state.VacancyCycleComplete || state.VacancyDeadlineArmed || state.VacancyEligible)
    {
        return;
    }

    StartVacancyInterval(state, gameplaySeconds);
}

/** Cancels old timing and makes a replacement participant's Outside state a baseline only. */
void FacilityVacancyLifecycle::ResetForParticipantReplacement(FacilityRuntimeState& state,
    const VacancyMembershipEvidence& evidence)
{
    state.VacancyOccupancyKnown = true;
    state.VacancyObservationActive = true;
    state.VacancyOccupied = false;
    state.VacancyIntervalIdentity = 0;
    state.VacancyStartUnpausedSeconds = 0.0;
    state.VacancyDeadlineArmed = false;
    state.VacancyAdmissionWaitingForCells = false;
    state.VacancyEligible = false;
    state.VacancyEntryObserved = false;
    state.VacancyDepartureQualified = false;
    state.VacancyParticipantIdentity = evidence.ParticipantIdentity;
    state.VacancyPawnIdentity = evidence.PawnIdentity;
    state.VacancyAbilitySystemIdentity = evidence.AbilitySystemIdentity;
    LOG_WARN("Replay: facility vacancy qualification cancelled because the authoritative participant changed");
}

/** Requires current load and nonzero participant, pawn and ASC identities. */
bool FacilityVacancyLifecycle::HasCurrentMembershipEvidence(
    const FacilityRuntimeState& state, const VacancyMembershipEvidence& evidence)
{
    return state.WorldLoadIdentity != 0
        && evidence.WorldLoadIdentity == state.WorldLoadIdentity
        && evidence.ParticipantIdentity != 0 && evidence.PawnIdentity != 0
        && evidence.AbilitySystemIdentity != 0;
}

/** Records exact local completion for the current regeneration attempt. */
bool FacilityVacancyLifecycle::MarkCycleComplete(FacilityRuntimeState& state,
    SDK::UWorld* world, std::uint64_t attemptIdentity)
{
    if (world == nullptr || state.VacancyWorld != world
        || (attemptIdentity != 0 && state.RegenerationAttemptIdentity != attemptIdentity))
    {
        LOG_WARN("Replay: stale local-completion notification rejected attempt=%llu",
            static_cast<unsigned long long>(attemptIdentity));
        return false;
    }

    if (attemptIdentity == 0)
    {
        state.RegenerationAttemptIdentity = NextIdentity();
    }
    state.VacancyCycleComplete = true;
    state.VacancyEntryObserved = state.VacancyOccupancyKnown && state.VacancyOccupied;
    state.VacancyDepartureQualified = false;
    state.VacancyDeadlineArmed = false;
    state.VacancyAdmissionWaitingForCells = false;
    state.VacancyEligible = false;
    LOG_INFO("Replay: local facility cycle completed attempt=%llu; waiting for observed entry and departure",
        static_cast<unsigned long long>(attemptIdentity));
    return true;
}

/** Creates a distinct attempt identity after a coordinator admission begins. */
std::uint64_t FacilityVacancyLifecycle::BeginAttempt(FacilityRuntimeState& state,
    SDK::UWorld* world)
{
    if (world == nullptr || state.VacancyWorld != world || state.VacancyFailureLatched)
    {
        return 0;
    }

    state.RegenerationAttemptIdentity = NextIdentity();
    state.ResetBatchMutationStarted = false;
    state.VacancyCycleComplete = false;
    state.VacancyEntryObserved = false;
    state.VacancyDepartureQualified = false;
    state.PreparedFinaleHandoffIdentity = 0;
    state.QueuedContinuationIdentity = 0;
    state.FinaleContinuationIdentity = 0;
    return state.RegenerationAttemptIdentity;
}

/** Assigns a request identity before posting one potentially droppable continuation. */
std::uint64_t FacilityVacancyLifecycle::BeginContinuation(FacilityRuntimeState& state)
{
    state.QueuedContinuationIdentity = NextIdentity();
    return state.QueuedContinuationIdentity;
}

/** Assigns a separate identity to one prepared-finale resident continuation. */
std::uint64_t FacilityVacancyLifecycle::BeginFinaleContinuation(FacilityRuntimeState& state)
{
    state.FinaleContinuationIdentity = NextIdentity();
    return state.FinaleContinuationIdentity;
}

/** Allocates identity for one prepared finale handoff independent of its queue ticket. */
std::uint64_t FacilityVacancyLifecycle::BeginFinaleHandoff(FacilityRuntimeState& state)
{
    state.PreparedFinaleHandoffIdentity = NextIdentity();
    return state.PreparedFinaleHandoffIdentity;
}

/** Expires an armed deadline once and returns its immutable callback ticket. */
bool FacilityVacancyLifecycle::ConsumeExpiredDeadline(FacilityRuntimeState& state,
    SDK::UWorld* world, double gameplaySeconds, VacancyDeadlineTicket* ticket)
{
    if (!state.VacancyDeadlineArmed)
    {
        return false;
    }
    if (world == nullptr || world != state.VacancyWorld || !state.VacancyObservationActive
        || !state.VacancyOccupancyKnown || state.VacancyOccupied
        || !state.VacancyDepartureQualified || state.VacancyFailureLatched || ticket == nullptr)
    {
        state.VacancyDeadlineArmed = false;
        state.VacancyEligible = false;
        return false;
    }

    if (!std::isfinite(gameplaySeconds) || gameplaySeconds < state.VacancyStartUnpausedSeconds)
    {
        InvalidateClock(state);
        return false;
    }
    if (gameplaySeconds - state.VacancyStartUnpausedSeconds < 3600.0)
    {
        return false;
    }

    state.VacancyDeadlineArmed = false;
    state.VacancyEligible = true;
    state.VacancyAdmissionWaitingForCells = false;
    ticket->World = world;
    ticket->WorldLoadIdentity = state.WorldLoadIdentity;
    ticket->VacancyIntervalIdentity = state.VacancyIntervalIdentity;
    LOG_INFO("Replay: vacancy deadline expired; regeneration admission requested world-load=%llu interval=%llu attempt=%llu",
        static_cast<unsigned long long>(state.WorldLoadIdentity),
        static_cast<unsigned long long>(state.VacancyIntervalIdentity),
        static_cast<unsigned long long>(state.RegenerationAttemptIdentity));
    return true;
}

/** Invalidates timing after a clock discontinuity and requires a new occupancy sample. */
void FacilityVacancyLifecycle::InvalidateClock(FacilityRuntimeState& state)
{
    state.VacancyDeadlineArmed = false;
    state.VacancyEligible = false;
    state.VacancyAdmissionWaitingForCells = false;
    state.VacancyOccupancyKnown = false;
    state.VacancyObservationActive = false;
    state.VacancyOccupied = false;
    LOG_WARN("Replay: vacancy interval invalidated by incompatible gameplay clock observation");
}

/** Cancels live vacancy work for the matching world without inventing a departure. */
void FacilityVacancyLifecycle::EndWorld(FacilityRuntimeState& state, SDK::UWorld* world)
{
    if (world != nullptr && state.VacancyWorld != world)
    {
        return;
    }

    if (state.VacancyWorld != nullptr)
    {
        LOG_INFO("Replay: vacancy world teardown; outstanding interval cancelled world-load=%llu",
            static_cast<unsigned long long>(state.WorldLoadIdentity));
    }
    state.VacancyWorld = nullptr;
    state.WorldLoadIdentity = NextIdentity();
    state.VacancyDeadlineArmed = false;
    state.VacancyAdmissionWaitingForCells = false;
    state.VacancyEligible = false;
    state.VacancyOccupancyKnown = false;
    state.VacancyObservationActive = false;
    state.VacancyOccupied = false;
    state.VacancyCycleComplete = false;
    state.VacancyEntryObserved = false;
    state.VacancyDepartureQualified = false;
    state.VacancyIntervalIdentity = 0;
    state.FinaleContinuationIdentity = 0;
    state.VacancyParticipantIdentity = 0;
    state.VacancyPawnIdentity = 0;
    state.VacancyAbilitySystemIdentity = 0;
    state.PendingLocalCompletionWorldLoadIdentity = 0;
    state.PendingLocalCompletionAttemptIdentity = 0;
    state.LocalCompletionPriorWorldLoadIdentity = 0;
    state.LocalCompletionPriorAttemptIdentity = 0;
    state.PendingCompletionPriorRecordKnown = false;
    state.LocalCompletionPriorGlobalCompletionKnown = false;
    state.LocalCompletionPriorRecordKnown = false;
    state.ResetCellResidencyKnown = false;
    state.ResetRelevantCellsResident = false;
}

/** Checks that delayed work still belongs to the current world and interval. */
bool FacilityVacancyLifecycle::IsCurrentTicket(const FacilityRuntimeState& state,
    const VacancyDeadlineTicket& ticket)
{
    return ticket.World != nullptr && ticket.World == state.VacancyWorld
        && ticket.WorldLoadIdentity == state.WorldLoadIdentity
        && ticket.VacancyIntervalIdentity != 0
        && ticket.VacancyIntervalIdentity == state.VacancyIntervalIdentity
        && state.VacancyEligible;
}

/** Starts one full 3,600-second interval for completed, currently known vacancy. */
void FacilityVacancyLifecycle::StartVacancyInterval(FacilityRuntimeState& state,
    double gameplaySeconds)
{
    state.VacancyIntervalIdentity = NextIdentity();
    state.VacancyStartUnpausedSeconds = gameplaySeconds;
    state.VacancyDeadlineArmed = true;
    state.VacancyEligible = false;
    LOG_INFO("Replay: one-hour vacancy interval started world-load=%llu interval=%llu",
        static_cast<unsigned long long>(state.WorldLoadIdentity),
        static_cast<unsigned long long>(state.VacancyIntervalIdentity));
}
}
