/** Implements facility-neutral occupancy qualification and regeneration cooldown ownership. */
#include "FacilityVacancyLifecycle.h"

#include "FacilityOccupancy.h"
#include "FacilityRuntimeState.h"
#include <cmath>

#ifdef _DEBUG
#include "Config/Config.h"
#endif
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
    state.RegenerationCooldownIdentity = 0;
    state.RegenerationCooldownStartGameplaySeconds = 0.0;
    state.RegenerationCooldownArmed = false;
    state.RegenerationCooldownExpired = false;
    state.RegenerationCooldownAdmissionWaiting = false;
    state.RegenerationCooldownAdmissionAttempted = false;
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
    state.PendingLocalCompletionWorldLoadIdentity = 0;
    state.PendingLocalCompletionAttemptIdentity = 0;
    state.PendingCompletionDepartureQualified = false;
    state.ProgressionClassificationInitialized = false;
    state.CompletedSaveAdmissionEligible = false;
    state.PlaythroughClassification = CompletionMessageClassification::Unknown;
    state.PlaythroughClassificationWorld = nullptr;
    state.LocalCompletionPriorClassification = 0;
    state.ResetLastCompletedStage = ResetMutationStage::None;
    state.ResetBatchMutationStarted = false;
    state.FoundableRepresentationRetryPending = false;
    state.FoundableRepresentationUsesInputContainer = false;
    state.FoundableRepresentationPersistentId = 0;
    state.FoundableRepresentationSpawnerGuid = {};
    state.QueuedContinuationIdentity = 0;
    state.LocalCompletionPriorWorldLoadIdentity = 0;
    state.LocalCompletionPriorAttemptIdentity = 0;
    state.PendingCompletionDepartureQualified = false;
    state.LocalCompletionPriorGlobalCompletionKnown = false;
}

/** Applies one complete aggregate sample for the matching authoritative world load. */
void FacilityVacancyLifecycle::ObserveAggregateOccupancy(FacilityRuntimeState& state,
    SDK::UWorld* world, const AggregateOccupancyEvidence& evidence, double gameplaySeconds)
{
    if (world == nullptr || state.VacancyWorld != world || state.WorldLoadIdentity == 0)
    {
        return;
    }
    if (evidence.WorldLoadIdentity != state.WorldLoadIdentity || !evidence.RosterComplete
        || evidence.Classification == OccupancyResult::Unknown)
    {
        ObserveUnknownOccupancy(state);
        return;
    }

    if (evidence.Classification == OccupancyResult::Inside)
    {
        ObserveInsideOccupancy(state);
        return;
    }

    ObserveOutsideOccupancy(state, gameplaySeconds);
}

/** Marks occupancy unresolved without changing an armed or expired cooldown. */
void FacilityVacancyLifecycle::ObserveUnknownOccupancy(FacilityRuntimeState& state)
{
    const bool logTransition = state.VacancyObservationActive;
    state.VacancyOccupancyKnown = false;
    state.VacancyObservationActive = false;
    state.VacancyOccupied = false;
    state.RegenerationCooldownAdmissionAttempted = false;

    if (logTransition)
    {
        LOG_INFO("Replay: aggregate facility occupancy became unknown, cooldown progress retained");
    }
}

/** Invalidates occupancy evidence while retaining same-cycle and cooldown qualification. */
void FacilityVacancyLifecycle::InvalidateOccupancy(FacilityRuntimeState& state)
{
    ObserveUnknownOccupancy(state);
}

/** Records that at least one relevant participant is inside the facility. */
void FacilityVacancyLifecycle::ObserveInsideOccupancy(FacilityRuntimeState& state)
{
    if (!state.VacancyOccupancyKnown || !state.VacancyOccupied)
    {
        LOG_INFO("Replay: aggregate facility occupancy confirmed Inside, regeneration admission is paused worldLoad = %llu",
            static_cast<unsigned long long>(state.WorldLoadIdentity));
    }

    state.VacancyOccupancyKnown = true;
    state.VacancyObservationActive = true;
    state.VacancyOccupied = true;
    state.VacancyEntryObserved = true;
    state.VacancyDepartureQualified = false;
    state.RegenerationCooldownAdmissionAttempted = false;
    state.PendingCompletionDepartureQualified = false;
}

/** Associates an aggregate departure with the native completion currently forwarding. */
void FacilityVacancyLifecycle::MarkPendingCompletionDeparture(FacilityRuntimeState& state)
{
    if (state.PendingLocalCompletionWorldLoadIdentity == state.WorldLoadIdentity
        && state.PendingLocalCompletionAttemptIdentity == state.RegenerationAttemptIdentity)
    {
        state.PendingCompletionDepartureQualified = true;
    }
}

/** Qualifies aggregate departure and starts one cooldown when the completed cycle has none. */
void FacilityVacancyLifecycle::ObserveOutsideOccupancy(FacilityRuntimeState& state,
    double gameplaySeconds)
{
    const bool directDeparture = state.VacancyOccupancyKnown && state.VacancyOccupied;
    const bool newlyOutside = !state.VacancyOccupancyKnown || state.VacancyOccupied;
    const bool vacancyRestored = !state.VacancyOccupancyKnown
        && (state.VacancyEntryObserved || state.VacancyDepartureQualified);
    state.VacancyOccupancyKnown = true;
    state.VacancyObservationActive = true;
    state.VacancyOccupied = false;

    if (directDeparture)
    {
        state.VacancyEntryObserved = false;
        state.VacancyDepartureQualified = true;
        state.RegenerationCooldownAdmissionAttempted = false;
        MarkPendingCompletionDeparture(state);
        LOG_INFO("Replay: aggregate facility occupancy confirmed Outside after Inside, departure qualified worldLoad = %llu",
            static_cast<unsigned long long>(state.WorldLoadIdentity));
    }
    else if (vacancyRestored)
    {
        state.VacancyEntryObserved = false;
        state.VacancyDepartureQualified = true;
        state.RegenerationCooldownAdmissionAttempted = false;
        MarkPendingCompletionDeparture(state);
        LOG_INFO("Replay: aggregate Outside occupancy restored after Unknown, departure evidence refreshed");
    }
    else if (!state.VacancyDepartureQualified)
    {
        if (newlyOutside)
        {
            LOG_INFO("Replay: aggregate facility occupancy confirmed Outside without a qualified departure worldLoad = %llu",
                static_cast<unsigned long long>(state.WorldLoadIdentity));
        }
        return;
    }

    if (!state.VacancyCycleComplete || state.RegenerationCooldownIdentity != 0)
    {
        return;
    }

    if (state.VacancyDepartureQualified)
    {
        StartRegenerationCooldown(state, gameplaySeconds);
    }
}

/** Records exact local completion for the current regeneration attempt. */
bool FacilityVacancyLifecycle::MarkCycleComplete(FacilityRuntimeState& state,
    SDK::UWorld* world, std::uint64_t attemptIdentity)
{
    if (world == nullptr || state.VacancyWorld != world
        || (attemptIdentity != 0 && state.RegenerationAttemptIdentity != attemptIdentity))
    {
        LOG_WARN("Replay: stale local completion notification rejected attempt = %llu",
            static_cast<unsigned long long>(attemptIdentity));
        return false;
    }

    const bool departureObservedDuringPendingCompletion =
        state.PendingLocalCompletionWorldLoadIdentity == state.WorldLoadIdentity
        && state.PendingLocalCompletionAttemptIdentity == attemptIdentity
        && state.PendingCompletionDepartureQualified
        && state.VacancyDepartureQualified
        && !(state.VacancyOccupancyKnown && state.VacancyOccupied);
    state.VacancyCycleComplete = true;
    state.VacancyEntryObserved = state.VacancyOccupancyKnown && state.VacancyOccupied;
    state.VacancyDepartureQualified = departureObservedDuringPendingCompletion;
    if (departureObservedDuringPendingCompletion)
    {
        state.VacancyEntryObserved = false;
    }
    state.RegenerationCooldownIdentity = 0;
    state.RegenerationCooldownStartGameplaySeconds = 0.0;
    state.RegenerationCooldownArmed = false;
    state.RegenerationCooldownExpired = false;
    state.RegenerationCooldownAdmissionWaiting = false;
    state.RegenerationCooldownAdmissionAttempted = false;
    ClearPendingCompletion(state, world);
    if (departureObservedDuringPendingCompletion)
    {
        LOG_INFO("Replay: facility completion retained its aggregate departure during native forwarding");
    }
    else
    {
        LOG_INFO("Replay: facility cycle completed attempt = %llu, waiting for aggregate entry and departure",
            static_cast<unsigned long long>(attemptIdentity));
    }
    return true;
}

/** Clears pending completion evidence without changing aggregate departure state. */
void FacilityVacancyLifecycle::ClearPendingCompletion(FacilityRuntimeState& state,
    SDK::UWorld* world)
{
    if (world == nullptr || state.VacancyWorld == world)
    {
        state.PendingLocalCompletionWorldLoadIdentity = 0;
        state.PendingLocalCompletionAttemptIdentity = 0;
        state.PendingCompletionDepartureQualified = false;
    }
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
    state.QueuedContinuationIdentity = 0;
    return state.RegenerationAttemptIdentity;
}

/** Assigns a request identity before posting one potentially droppable continuation. */
std::uint64_t FacilityVacancyLifecycle::BeginContinuation(FacilityRuntimeState& state)
{
    state.QueuedContinuationIdentity = NextIdentity();
    return state.QueuedContinuationIdentity;
}

/** Advances the native gameplay cooldown without coupling it to current occupancy. */
void FacilityVacancyLifecycle::AdvanceRegenerationCooldown(FacilityRuntimeState& state,
    SDK::UWorld* world, double gameplaySeconds)
{
    if (!state.RegenerationCooldownArmed || state.RegenerationCooldownExpired)
    {
        return;
    }
    if (world == nullptr || world != state.VacancyWorld || state.WorldLoadIdentity == 0)
    {
        return;
    }

    if (!std::isfinite(gameplaySeconds)
        || gameplaySeconds < state.RegenerationCooldownStartGameplaySeconds)
    {
        InvalidateClock(state);
        return;
    }
    double cooldownDurationSeconds = 3600.0;
#ifdef _DEBUG
    IPluginSelf* self = GetSelf();
    if (ReplayConfig::ReadEnableShortCooldown(self))
    {
        cooldownDurationSeconds = 60.0;
    }
#endif
    if (gameplaySeconds - state.RegenerationCooldownStartGameplaySeconds < cooldownDurationSeconds)
    {
        return;
    }

    state.RegenerationCooldownArmed = false;
    state.RegenerationCooldownExpired = true;
    LOG_INFO("Replay: regeneration cooldown expired, admission will follow current occupancy and residency worldLoad = %llu, cooldown = %llu, attempt = %llu",
        static_cast<unsigned long long>(state.WorldLoadIdentity),
        static_cast<unsigned long long>(state.RegenerationCooldownIdentity),
        static_cast<unsigned long long>(state.RegenerationAttemptIdentity));
}

/** Issues one safe attempt token for an expired cooldown and current complete Outside sample. */
bool FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(FacilityRuntimeState& state,
    SDK::UWorld* world, RegenerationCooldownTicket* ticket)
{
    if (ticket == nullptr || world == nullptr || world != state.VacancyWorld
        || state.WorldLoadIdentity == 0 || state.RegenerationCooldownIdentity == 0
        || !state.RegenerationCooldownExpired
        || !state.VacancyObservationActive || !state.VacancyOccupancyKnown
        || state.VacancyOccupied || state.VacancyFailureLatched
        || state.RegenerationCooldownAdmissionAttempted)
    {
        return false;
    }

    state.RegenerationCooldownAdmissionAttempted = true;
    ticket->World = world;
    ticket->WorldLoadIdentity = state.WorldLoadIdentity;
    ticket->CooldownIdentity = state.RegenerationCooldownIdentity;
    return true;
}

/** Allows a fresh attempt after the current admission was held for resident cells. */
void FacilityVacancyLifecycle::AllowCooldownAdmissionRetry(FacilityRuntimeState& state)
{
    state.RegenerationCooldownAdmissionAttempted = false;
}

/** Retires the prior cycle's cooldown after an ordinary or finale reset branch succeeds. */
bool FacilityVacancyLifecycle::RetireRegenerationCooldown(FacilityRuntimeState& state)
{
    const bool completed = state.RegenerationCooldownExpired && state.RegenerationCooldownIdentity != 0;
    state.RegenerationCooldownIdentity = 0;
    state.RegenerationCooldownStartGameplaySeconds = 0.0;
    state.RegenerationCooldownArmed = false;
    state.RegenerationCooldownExpired = false;
    state.RegenerationCooldownAdmissionWaiting = false;
    state.RegenerationCooldownAdmissionAttempted = false;
    return completed;
}

/** Invalidates the native cooldown after a clock discontinuity and requires fresh occupancy. */
void FacilityVacancyLifecycle::InvalidateClock(FacilityRuntimeState& state)
{
    state.RegenerationCooldownIdentity = 0;
    state.RegenerationCooldownStartGameplaySeconds = 0.0;
    state.RegenerationCooldownArmed = false;
    state.RegenerationCooldownExpired = false;
    state.RegenerationCooldownAdmissionWaiting = false;
    state.RegenerationCooldownAdmissionAttempted = false;
    state.VacancyOccupancyKnown = false;
    state.VacancyObservationActive = false;
    state.VacancyOccupied = false;
    LOG_WARN("Replay: regeneration cooldown invalidated by incompatible gameplay clock observation");
}

/** Cancels live occupancy and cooldown work for the matching world without inventing a departure. */
void FacilityVacancyLifecycle::EndWorld(FacilityRuntimeState& state, SDK::UWorld* world)
{
    if (world != nullptr && state.VacancyWorld != world)
    {
        return;
    }

    if (state.VacancyWorld != nullptr)
    {
        LOG_INFO("Replay: facility world teardown, outstanding cooldown cancelled worldLoad = %llu",
            static_cast<unsigned long long>(state.WorldLoadIdentity));
    }
    state.VacancyWorld = nullptr;
    state.WorldLoadIdentity = NextIdentity();
    state.RegenerationCooldownIdentity = 0;
    state.RegenerationCooldownStartGameplaySeconds = 0.0;
    state.RegenerationCooldownArmed = false;
    state.RegenerationCooldownExpired = false;
    state.RegenerationCooldownAdmissionWaiting = false;
    state.RegenerationCooldownAdmissionAttempted = false;
    state.FoundableRepresentationRetryPending = false;
    state.FoundableRepresentationUsesInputContainer = false;
    state.FoundableRepresentationPersistentId = 0;
    state.FoundableRepresentationSpawnerGuid = {};
    state.VacancyOccupancyKnown = false;
    state.VacancyObservationActive = false;
    state.VacancyOccupied = false;
    state.VacancyCycleComplete = false;
    state.VacancyEntryObserved = false;
    state.VacancyDepartureQualified = false;
    state.ResetLastCompletedStage = ResetMutationStage::None;
    state.LocalCompletionPriorWorldLoadIdentity = 0;
    state.LocalCompletionPriorAttemptIdentity = 0;
    state.PendingLocalCompletionWorldLoadIdentity = 0;
    state.PendingLocalCompletionAttemptIdentity = 0;
    state.PendingCompletionDepartureQualified = false;
    state.LocalCompletionPriorGlobalCompletionKnown = false;
    state.ProgressionClassificationInitialized = false;
    state.CompletedSaveAdmissionEligible = false;
    state.PlaythroughClassification = CompletionMessageClassification::Unknown;
    state.PlaythroughClassificationWorld = nullptr;
    state.LocalCompletionPriorClassification = 0;
    state.ResetCellResidencyKnown = false;
    state.ResetRelevantCellsResident = false;
}

/** Checks that delayed work still belongs to the current world and cooldown. */
bool FacilityVacancyLifecycle::IsCurrentTicket(const FacilityRuntimeState& state,
    const RegenerationCooldownTicket& ticket)
{
    return ticket.World != nullptr && ticket.World == state.VacancyWorld
        && ticket.WorldLoadIdentity == state.WorldLoadIdentity
        && ticket.CooldownIdentity != 0
        && ticket.CooldownIdentity == state.RegenerationCooldownIdentity
        && state.RegenerationCooldownExpired;
}

/** Starts the gameplay cooldown after qualified completion and departure. */
void FacilityVacancyLifecycle::StartRegenerationCooldown(FacilityRuntimeState& state,
    double gameplaySeconds)
{
    if (!std::isfinite(gameplaySeconds))
    {
        InvalidateClock(state);
        return;
    }

    state.RegenerationCooldownIdentity = NextIdentity();
    state.RegenerationCooldownStartGameplaySeconds = gameplaySeconds;
    state.RegenerationCooldownArmed = true;
    state.RegenerationCooldownExpired = false;
    state.RegenerationCooldownAdmissionWaiting = false;
    state.RegenerationCooldownAdmissionAttempted = false;
    LOG_INFO("Replay: regeneration cooldown started after qualified departure worldLoad = %llu, cooldown = %llu",
        static_cast<unsigned long long>(state.WorldLoadIdentity),
        static_cast<unsigned long long>(state.RegenerationCooldownIdentity));
}
}
