/** Implements the authored FE1 progression rules and the existing queued save-load dispatch. */
#include "FE1Progression.h"
#include "FE1DeviceTargets.h"
#include "FE1DoorCatalog.h"
#include "FE1Facility.h"
#include "FE1Finale.h"
#include "FE1SpawnerCatalog.h"
#include "Facilities/FacilityDefinition.h"
#include "Config/Config.h"
#include "Native/NativeApi.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/Facility/FacilityOccupancy.h"
#include "Services/Facility/FacilityResetCoordinator.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include "Services/Facility/FacilityVacancyLifecycle.h"
#include "Services/GameplayAuthorityService.h"
#include "Services/Gameplay/PlayerRestorationService.h"
#include "Services/Presentation/CompletionPresentationNetwork.h"
#include "Services/Regeneration/FoundableRegeneration.h"
#include "Services/Regeneration/SpawnerRegeneration.h"
#include "Services/Regeneration/TimelineDeviceRegeneration.h"
#include "plugin_helpers.h"

#include "FE1FoundableCatalog.h"
#include "FE1InfectionCatalog.h"

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))

#include <algorithm>
#include <type_traits>
#include <cmath>
#include <string>
#include <unordered_map>

#pragma push_macro("min")
#pragma push_macro("max")
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#include "MassEntity_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
namespace
{
struct NativeSpawnerClassMatch
{
    SDK::FWeakObjectPtr Identity{};
    bool Matches = false;
};

std::unordered_map<const SDK::UStruct*, NativeSpawnerClassMatch> g_nativeSpawnerClassMatches;
}

#ifdef _DEBUG
bool FE1Progression::_debugSuppressionReported = false;
std::array<FE1Progression::RedKeycardDiagnosticSnapshot, 3> FE1Progression::_lastRedKeycardDiagnostics{};

void FE1Progression::ClearKeycardDiagnostics()
{
    _lastRedKeycardDiagnostics = {};
}

/** Reports exact FE1 shortcut diagnostics after native forwarding has been decided. */
void FE1Progression::ReportKeycardValidation(SDK::ACrMegamachineDoor* door,
    bool restrictionActive, bool nativeValidationCalled, bool nativeValidationResult)
{
    const int32_t doorIndex = door == nullptr ? -1
        : GetRedKeycardShortcutIndex(door->Guid);
    if (doorIndex >= 0)
    {
        RedKeycardDiagnosticSnapshot snapshot{};
        CollectRedKeycardDiagnosticEvidence(door, restrictionActive, &snapshot);
        snapshot.nativeValidationCalled = nativeValidationCalled ? 1 : 0;
        snapshot.nativeValidationResult = nativeValidationCalled
            ? (nativeValidationResult ? 1 : 0) : -1;
        ReportRedKeycardDiagnostic(doorIndex, snapshot);
    }
}

#endif

SDK::UClass* FE1Progression::_aiSpawnerClass = nullptr;

const FacilityResetPlan& FE1Progression::ResetPlan()
{
    static const FacilityResetPlan plan{
        {
            FE1SpawnerCatalog::OrdinaryNonFinaleCount,
            FE1SpawnerCatalog::ShouldResetFinishedSpawnerGuid,
            FE1Facility::Definition().IsOrdinaryCell,
            IsForgottenEngineActive
        },
        FE1DeviceTargets::BackupGenerator,
        FE1DeviceTargets::ControlStation,
        FE1DoorCatalog::Targets,
        FE1InfectionCatalog::Placements,
        FE1InfectionCatalog::DoorProgressionVolumes,
        FE1InfectionCatalog::ResidentCells,
        FE1FoundableCatalog::Definition(),
        FE1DeviceTargets::CentralCore,
        HasCurrentCompletedNativeState,
        HasSharedRegenerationAdmission,
        ConfirmNoResidentBackupGenerator,
        ConfirmNoResidentFE1Doors,
        FE1Finale::PreflightNativeRegeneration,
        FE1Finale::RetireInactiveFinaleSpawnerWork,
        "FE1",
        "backup generator",
        "generator",
        "Central Core"
    };
    return plan;
}

/** Confirms authority, aggregate vacancy, readiness and unloaded authored reset cells. */
bool FE1Progression::HasSharedRegenerationAdmission(SDK::UWorld* world)
{
    if (world == nullptr)
    {
        return false;
    }

    const AggregateOccupancySnapshot snapshot = FacilityOccupancy::ReadAggregate(
        world, FE1Facility::Definition());
    return FacilityOccupancy::CanAuthorizeRegeneration(snapshot.RosterComplete,
        snapshot.Classification, PlayerRestorationService::HasPendingRestoration(world))
        && AreResetRelevantCellsUnloaded(world);
}

/** Uses the reusable bounded level inspection with FE1's exact authored cell set. */
bool FE1Progression::AreResetRelevantCellsUnloaded(SDK::UWorld* world)
{
    return FacilityInspection::AreAuthoredCellsUnloaded(
        world, FE1Facility::IsResetRelevantCell);
}

/** Queues one evaluation after native experience restoration on ModLoader's game thread. */
void FE1Progression::StartPendingSaveLoadRearm()
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (!ReplayConfig::IsEnabled() || !facilityState.SaveLoadRearmPending || facilityState.RuntimeEvaluationQueued
        || !GameplayAuthorityService::IsWorldExperienceReady(facilityState.PendingRearmWorld) || FacilityLifecycle::RuntimeSelf() == nullptr
        || FacilityLifecycle::RuntimeSelf()->hooks == nullptr || FacilityLifecycle::RuntimeSelf()->hooks->Engine == nullptr
        || FacilityLifecycle::RuntimeSelf()->hooks->Engine->PostToGameThread == nullptr)
    {
        return;
    }

    facilityState.RuntimeEvaluationQueued = true;
    const std::uint64_t continuationIdentity = FacilityVacancyLifecycle::BeginContinuation(facilityState);
    void* continuationContext = reinterpret_cast<void*>(
        static_cast<std::uintptr_t>(continuationIdentity));
    FacilityLifecycle::RuntimeSelf()->hooks->Engine->PostToGameThread(
        RunPendingSaveLoadEvaluation, continuationContext);
}

/** Submits one expired cooldown to existing admission and regeneration paths. */
void FE1Progression::OnRegenerationCooldownAdmission(const RegenerationCooldownTicket& ticket)
{
    auto& facilityState = FE1Facility::RuntimeState();
    if (!FacilityVacancyLifecycle::IsCurrentTicket(facilityState, ticket))
    {
        LOG_WARN("Replay: Stale regeneration cooldown admission rejected: worldLoadId = %llu, cooldownId = %llu",
            static_cast<unsigned long long>(ticket.WorldLoadIdentity),
            static_cast<unsigned long long>(ticket.CooldownIdentity));
        return;
    }

    if (PlayerRestorationService::HasPendingRestoration(ticket.World))
    {
        facilityState.RegenerationCooldownAdmissionWaiting = true;
        FacilityVacancyLifecycle::AllowCooldownAdmissionRetry(facilityState);
        return;
    }

    if (facilityState.FoundableRepresentationRetryPending
        && !IsDeferredFoundableRepresentationReady(ticket.World))
    {
        if (!facilityState.RegenerationCooldownAdmissionWaiting)
        {
            LOG_INFO("Replay: Expired cooldown remains pending while the foundable Mass representation retires");
        }
        facilityState.RegenerationCooldownAdmissionWaiting = true;
        FacilityVacancyLifecycle::AllowCooldownAdmissionRetry(facilityState);
        return;
    }

    if (!AreResetRelevantCellsUnloaded(ticket.World))
    {
        if (!facilityState.RegenerationCooldownAdmissionWaiting)
        {
            LOG_INFO("Replay: FE1 regeneration cooldown expired while reset cells remain resident, eligibility is retained until they unload");
        }
        facilityState.RegenerationCooldownAdmissionWaiting = true;
        FacilityVacancyLifecycle::AllowCooldownAdmissionRetry(facilityState);
        return;
    }

    facilityState.RegenerationCooldownAdmissionWaiting = false;
    RunAdmittedRegenerationCooldown(ticket);

}

/** Runs the existing ordinary and finale reset branches after shared admission. */
void FE1Progression::RunAdmittedRegenerationCooldown(
    const RegenerationCooldownTicket& ticket)
{
    auto& facilityState = FE1Facility::RuntimeState();
    LOG_INFO("Replay: FE1 cooldown regeneration admission started: worldLoadId = %llu, cooldownId = %llu",
        static_cast<unsigned long long>(ticket.WorldLoadIdentity),
        static_cast<unsigned long long>(ticket.CooldownIdentity));
    const VacancyResetOutcome resetOutcome = RunVacancyRegeneration(ticket.World);
    if (resetOutcome == VacancyResetOutcome::MutationUncertain)
    {
        LOG_ERROR("Replay: FE1 vacancy regeneration failed after possible native mutation, automatic retries are suppressed for this world load: attemptId = %llu",
            static_cast<unsigned long long>(facilityState.RegenerationAttemptIdentity));
        return;
    }

    if (resetOutcome != VacancyResetOutcome::Succeeded)
    {
        if (resetOutcome == VacancyResetOutcome::RetryablePreflightDeferral)
        {
            facilityState.RegenerationCooldownAdmissionWaiting = true;
            FacilityVacancyLifecycle::AllowCooldownAdmissionRetry(facilityState);
        }
        else
        {
            facilityState.RegenerationCooldownAdmissionWaiting = false;
        }
        return;
    }

    LOG_INFO("Replay: FE1 native regeneration completed: attemptId = %llu",
        static_cast<unsigned long long>(facilityState.RegenerationAttemptIdentity));
    facilityState.CompletedSaveAdmissionEligible = false;
    facilityState.PlaythroughClassification =
        CompletionMessageClassification::SubsequentPlaythrough;
    facilityState.ProgressionClassificationInitialized = true;
    facilityState.PlaythroughClassificationWorld = ticket.World;
    if (FacilityVacancyLifecycle::RetireRegenerationCooldown(facilityState))
    {
        FE1Finale::NotifyRegenerationSucceeded(ticket.World);
    }
}

/** Distinguishes retryable deferral, rejected preflight, successful work and uncertain mutation. */
FE1Progression::VacancyResetOutcome FE1Progression::RunVacancyRegeneration(
    SDK::UWorld* world)
{
    auto& state = FE1Facility::RuntimeState();
    FacilityResetCoordinator coordinator(FacilityLifecycle::RuntimeSelf(),
        FE1Facility::Definition().ResetPlan(), state);
    const bool applied = coordinator.ResetRegeneration(world, true);
    if (applied)
    {
        return VacancyResetOutcome::Succeeded;
    }

    if (state.ResetBatchMutationStarted)
    {
        return VacancyResetOutcome::MutationUncertain;
    }

    if (state.FoundableRepresentationRetryPending)
    {
        return VacancyResetOutcome::RetryablePreflightDeferral;
    }

    LOG_WARN("Replay: FE1 regeneration stopped before native writes during preflight");
    return VacancyResetOutcome::PreflightRejected;
}

/** Captures the exact station record scalars before native completion can publish changes. */
CompletionMessageClassification FE1Progression::CaptureLocalCompletionRecord(
    SDK::ACrMegamachineMainEngine* station)
{
    auto& state = FE1Facility::RuntimeState();
    state.LocalCompletionPriorRecordState = -1;
    state.LocalCompletionPriorRecordTime = -1.0f;
    state.LocalCompletionPriorRecordActivated = false;
    state.LocalCompletionPriorGlobalCompletionKnown = false;
    state.LocalCompletionPriorWorldLoadIdentity = 0;
    state.LocalCompletionPriorAttemptIdentity = 0;
    const SDK::ULevel* stationLevel = station != nullptr ? station->GetLevel() : nullptr;
    SDK::UWorld* world = stationLevel != nullptr ? (*NativeApi::Functions().Mapped.LevelOwningWorld.In(stationLevel)) : nullptr;
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    if (station == nullptr || station->bIsLoading || world == nullptr
        || state.VacancyWorld != world || state.WorldLoadIdentity == 0
        || !state.ProgressionClassificationInitialized
        || state.PlaythroughClassificationWorld != world
        || !IsQualifiedPlaythroughClassification(state.PlaythroughClassification)
        || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || gameState == nullptr || (*NativeApi::Functions().Mapped.ActorRole.In(gameState)) != SDK::ENetRole::ROLE_Authority
        || REPLAY_MAPPED_VALUE(GameStateForgottenEngineHelper, gameState, SDK::ACrForgottenEngineReplicationHelper*) == nullptr)
    {
        return CompletionMessageClassification::Unknown;
    }

    auto* helper = REPLAY_MAPPED_VALUE(GameStateForgottenEngineHelper, gameState,
        SDK::ACrForgottenEngineReplicationHelper*);
    const SDK::ECrMegamachineState globalState = REPLAY_MAPPED_VALUE(ForgottenEngineState,
        helper, decltype(SDK::ACrForgottenEngineReplicationHelper::ForgottenEngineState));
    if (globalState != SDK::ECrMegamachineState::Inactive
        && globalState != SDK::ECrMegamachineState::Active)
    {
        return CompletionMessageClassification::Unknown;
    }

    const bool stationRecordAvailable = ReadStationRecord(gameState, &record)
        && record != nullptr;
    if (stationRecordAvailable)
    {
        state.LocalCompletionPriorRecordState = static_cast<std::int32_t>(
            REPLAY_MAPPED_VALUE(TimelineDeviceState, record,
                decltype(SDK::FMegamachineTimelineDeviceSaveData::State)));
        state.LocalCompletionPriorRecordTime = REPLAY_MAPPED_VALUE(TimelineDeviceTime,
            record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime));
        state.LocalCompletionPriorRecordActivated = REPLAY_MAPPED_VALUE(
            TimelineDeviceActivated, record,
            decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated));
    }
    state.LocalCompletionPriorClassification = static_cast<std::uint8_t>(
        state.PlaythroughClassification);
    state.LocalCompletionPriorGlobalCompletionActive = globalState
        == SDK::ECrMegamachineState::Active;
    state.LocalCompletionPriorGlobalCompletionKnown = true;
    state.LocalCompletionPriorWorldLoadIdentity = state.WorldLoadIdentity;
    state.LocalCompletionPriorAttemptIdentity = state.RegenerationAttemptIdentity;
    state.PendingLocalCompletionWorldLoadIdentity = state.WorldLoadIdentity;
    state.PendingLocalCompletionAttemptIdentity = state.RegenerationAttemptIdentity;
    state.PendingCompletionDepartureQualified = false;
    return state.PlaythroughClassification;
}

/** Returns the transient world-scoped classification captured at experience readiness. */
CompletionMessageClassification FE1Progression::ReadPlaythroughClassification(SDK::UWorld* world)
{
    const FacilityRuntimeState& state = FE1Facility::RuntimeState();
    return state.ProgressionClassificationInitialized
            && state.PlaythroughClassificationWorld == world
        ? state.PlaythroughClassification
        : CompletionMessageClassification::Unknown;
}

/** Classifies native progression once after experience and save readiness. */
CompletionMessageClassification FE1Progression::ClassifyPlaythroughAtReadiness(
    SDK::UWorld* world)
{
    auto& state = FE1Facility::RuntimeState();
    if (state.ProgressionClassificationInitialized
        && state.PlaythroughClassificationWorld == world)
    {
        return state.PlaythroughClassification;
    }
    state.ProgressionClassificationInitialized = true;
    state.PlaythroughClassificationWorld = world;
    const SavedProgressionClassification classification = GameplayAuthorityService::AllowsGameplayMutation(world)
        ? ClassifySavedProgression(world) : SavedProgressionClassification::Unknown;
    state.CompletedSaveAdmissionEligible = classification
        == SavedProgressionClassification::CompletedLocalPlaythrough;
    state.PlaythroughClassification =
        FE1CompletedSavePolicy::ToPresentationClassification(classification);
    LOG_INFO("Replay: FE1 initial progression classified: nativeClassification = %s, presentation = %s, worldLoadId = %llu",
        SavedProgressionClassificationName(classification),
        PresentationClassificationName(state.PlaythroughClassification),
        static_cast<unsigned long long>(state.WorldLoadIdentity));
    return state.PlaythroughClassification;
}

/** Marks a terminal station cycle pending after shared native forwarding returns. */
bool FE1Progression::ObserveLocalCompletion(SDK::ACrMegamachineMainEngine* station,
    CompletionMessageClassification classification)
{
    const SDK::ULevel* stationLevel = station != nullptr ? station->GetLevel() : nullptr;
    SDK::UWorld* world = stationLevel != nullptr ? (*NativeApi::Functions().Mapped.LevelOwningWorld.In(stationLevel)) : nullptr;
    if (!GameplayAuthorityService::AllowsGameplayMutation(world))
    {
        return false;
    }

    auto& facilityState = FE1Facility::RuntimeState();
    if (station == nullptr || REPLAY_MAPPED_VALUE(TimelineCurrentState, station, decltype(SDK::ACrTimelineEvent::CurrentState)) != SDK::ECrTimelineState::Completed
        || world == nullptr || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf()))
    {
    LOG_WARN("Replay: FE1 native completion rejected because the terminal state or current world could not be confirmed");
        FacilityVacancyLifecycle::ClearPendingCompletion(facilityState, world);
        return false;
    }

    auto* gameState = static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    const SDK::ECrMegamachineState currentGlobalState = gameState != nullptr
        && REPLAY_MAPPED_VALUE(GameStateForgottenEngineHelper, gameState, SDK::ACrForgottenEngineReplicationHelper*) != nullptr
        ? REPLAY_MAPPED_VALUE(ForgottenEngineState, REPLAY_MAPPED_VALUE(GameStateForgottenEngineHelper, gameState, SDK::ACrForgottenEngineReplicationHelper*), decltype(SDK::ACrForgottenEngineReplicationHelper::ForgottenEngineState))
        : SDK::ECrMegamachineState::Undefined;
    const bool currentGlobalActive = currentGlobalState == SDK::ECrMegamachineState::Active;
    if (!MatchesCapturedLocalCompletion(facilityState, station, currentGlobalActive))
    {
        LogRejectedLocalCompletion(facilityState, station, currentGlobalActive);
        FacilityVacancyLifecycle::ClearPendingCompletion(facilityState, world);
        return false;
    }

    CommitAcceptedLocalCompletion(facilityState, world, classification);
    return true;
}

/** Publishes a validated completion and makes one subsequent-playthrough reward attempt. */
void FE1Progression::CommitAcceptedLocalCompletion(FacilityRuntimeState& state,
    SDK::UWorld* world, CompletionMessageClassification classification)
{
    CommitNativeCompletionCycle(state, world);
    if (classification != CompletionMessageClassification::SubsequentPlaythrough)
    {
        return;
    }

    const AggregateOccupancySnapshot occupancy = FacilityOccupancy::ReadAggregate(
        world, FE1Facility::Definition());
    const std::uint32_t eligibleParticipants = FacilityOccupancy::CountRewardEligible(occupancy);

    (void)FoundableRegeneration::AwardReplayCompletionReward(
        FacilityLifecycle::RuntimeSelf(), world,
        FE1FoundableCatalog::ReplayCompletionRewardPlacementGuid,
        FE1FoundableCatalog::ReplayCompletionRewardWarbondItemClassPath,
        eligibleParticipants);
}

/** Logs captured record and lifecycle evidence for one rejected native completion. */
void FE1Progression::LogRejectedLocalCompletion(const FacilityRuntimeState& state,
    const SDK::ACrMegamachineMainEngine* station, bool currentGlobalActive)
{
    const char* stationState = state.LocalCompletionPriorRecordState < 0
        ? "unavailable"
        : TimelineDeviceStateName(state.LocalCompletionPriorRecordState);
    LOG_WARN("Replay: FE1 native completion rejected: stationState = %s, stationStateValue = %d, stationTime = %.6f, stationActivated = %s, attemptIdentity = %llu, currentAttemptIdentity = %llu, worldLoadId = %llu, currentWorldLoadId = %llu, globalStateCaptured = %s, priorGlobalActive = %s, currentGlobalActive = %s, cycleComplete = %s, stationLoading = %s",
        stationState, state.LocalCompletionPriorRecordState,
        state.LocalCompletionPriorRecordTime,
        state.LocalCompletionPriorRecordActivated ? "yes" : "no",
        static_cast<unsigned long long>(state.LocalCompletionPriorAttemptIdentity),
        static_cast<unsigned long long>(state.RegenerationAttemptIdentity),
        static_cast<unsigned long long>(state.LocalCompletionPriorWorldLoadIdentity),
        static_cast<unsigned long long>(state.WorldLoadIdentity),
        state.LocalCompletionPriorGlobalCompletionKnown ? "yes" : "no",
        state.LocalCompletionPriorGlobalCompletionActive ? "yes" : "no",
        currentGlobalActive ? "yes" : "no",
        state.VacancyCycleComplete ? "yes" : "no",
        station != nullptr && station->bIsLoading ? "yes" : "no");
}

/** Receives ModLoader's game-thread continuation without retaining a callback-owned world. */
void FE1Progression::RunPendingSaveLoadEvaluation(void* context)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    const std::uint64_t continuationIdentity = static_cast<std::uint64_t>(
        reinterpret_cast<std::uintptr_t>(context));
    if (continuationIdentity == 0
        || continuationIdentity != facilityState.QueuedContinuationIdentity)
    {
        LOG_WARN("Replay: Stale save load continuation rejected: continuationId = %llu",
            static_cast<unsigned long long>(continuationIdentity));
        return;
    }
    facilityState.RuntimeEvaluationQueued = false;
    facilityState.QueuedContinuationIdentity = 0;
    if (FacilityLifecycle::RuntimeSelf() == nullptr || FacilityLifecycle::RuntimeSelf()->hooks == nullptr || FacilityLifecycle::RuntimeSelf()->hooks->Engine == nullptr
        || FacilityLifecycle::RuntimeSelf()->hooks->Engine->IsGameThread == nullptr
        || !FacilityLifecycle::RuntimeSelf()->hooks->Engine->IsGameThread())
    {
        LOG_WARN("Replay: FE1 reset preflight denied because the continuation was not on the game thread");
        return;
    }

    EvaluatePendingSaveLoad();
}

/** Routes one matching save-load request to its existing progression continuation. */
void FE1Progression::EvaluatePendingSaveLoad()
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (!ReplayConfig::IsEnabled() || !facilityState.SaveLoadRearmPending)
    {
        return;
    }

    SDK::UWorld* requestedWorld = facilityState.PendingRearmWorld;
    if (requestedWorld == nullptr || requestedWorld != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf()))
    {
        Replay::FacilityLifecycle::ConsumeSaveLoad(Replay::FE1Facility::RuntimeState());
        LOG_WARN("Replay: FE save load admission discarded because the authoritative world changed");
        return;
    }

    if (!IsStartupCompletedSaveEligible(requestedWorld))
    {
        Replay::FacilityLifecycle::ConsumeSaveLoad(Replay::FE1Facility::RuntimeState());
        return;
    }

    if (facilityState.FoundableRepresentationRetryPending
        && !IsDeferredFoundableRepresentationReady(requestedWorld))
    {
        facilityState.SaveLoadAdmissionDeferred = true;
        LOG_INFO("Replay: Completed save regeneration remains pending while a foundable Mass representation retires");
        return;
    }

    if (!IsCompletedSaveAdmissionReady(requestedWorld))
    {
        return;
    }

    AdmitCompletedSaveRegeneration(requestedWorld);
}

/** Commits the existing coordinator path after cached completed-save admission. */
void FE1Progression::AdmitCompletedSaveRegeneration(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    LOG_INFO("Replay: FE save load regeneration admitted using the cached completed save classification");

    FacilityResetCoordinator coordinator(FacilityLifecycle::RuntimeSelf(),
        FE1Facility::Definition().ResetPlan(), facilityState);
    const bool resetApplied = coordinator.ResetRegeneration(world);
    if (facilityState.FoundableRepresentationRetryPending
        && !facilityState.ResetBatchMutationStarted)
    {
        facilityState.SaveLoadAdmissionDeferred = true;
        return;
    }

    Replay::FacilityLifecycle::ConsumeSaveLoad(facilityState);
    if (resetApplied)
    {
        facilityState.CompletedSaveAdmissionEligible = false;
        facilityState.PlaythroughClassification =
            CompletionMessageClassification::SubsequentPlaythrough;
        facilityState.ProgressionClassificationInitialized = true;
        facilityState.PlaythroughClassificationWorld = world;
        FE1Finale::NotifyRegenerationSucceeded(world);
    }
}

/** Reconsiders deferred completed-save cell admission at the bounded observation interval.
 * @param world Current engine world; ignored unless it is the active FE1 load.
 * @sideeffects May queue the existing save-load continuation after safe residency.
 */
void FE1Progression::ObserveResetCellResidency(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    if (world == nullptr || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || world != facilityState.VacancyWorld
        || (facilityState.SaveLoadAdmissionDeferred
            && facilityState.PendingRearmWorld != world))
    {
        return;
    }

    if (!facilityState.SaveLoadAdmissionDeferred)
    {
        return;
    }

    if (!facilityState.VacancyOccupancyKnown || !facilityState.VacancyObservationActive
        || facilityState.VacancyOccupied)
    {
        return;
    }

    if (facilityState.FoundableRepresentationRetryPending)
    {
        ObserveDeferredFoundableRepresentation(world, facilityState);
        return;
    }

    const bool cellsUnloaded = AreResetRelevantCellsUnloaded(world);
    facilityState.ResetCellResidencyKnown = true;
    facilityState.ResetRelevantCellsResident = !cellsUnloaded;
    if (!cellsUnloaded || PlayerRestorationService::HasPendingRestoration(world))
    {
        return;
    }

    if (facilityState.SaveLoadAdmissionDeferred)
    {
        facilityState.SaveLoadAdmissionDeferred = false;
        StartPendingSaveLoadRearm();
    }

}

/** Resumes completed-save admission after its blocked native identity retires.
 * @param world Current authoritative FE1 world.
 * @param facilityState Existing state holding the placement and persistent identity.
 */
void FE1Progression::ObserveDeferredFoundableRepresentation(
    SDK::UWorld* world, FacilityRuntimeState& facilityState)
{
    if (!IsDeferredFoundableRepresentationReady(world))
    {
        return;
    }

    if (facilityState.SaveLoadRearmPending)
    {
        const bool cellsUnloaded = AreResetRelevantCellsUnloaded(world);
        facilityState.ResetCellResidencyKnown = true;
        facilityState.ResetRelevantCellsResident = !cellsUnloaded;
        if (cellsUnloaded)
        {
            QueueDeferredFoundableSaveLoad(facilityState);
        }
        return;
    }

}

/** Denies the reset if the authored generator actor is resident in either FE1 cell. */
bool FE1Progression::ConfirmNoResidentBackupGenerator(IPluginSelf* self, SDK::UWorld* world)
{
    if (world == nullptr || (*NativeApi::Functions().Mapped.WorldLevels.In(world)).Num() == 0)
    {
        return false;
    }

    for (SDK::ULevel* level : (*NativeApi::Functions().Mapped.WorldLevels.In(world)))
    {
        if (level == nullptr || (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) != world)
        {
            return false;
        }

        std::string packageName;
        if (!Replay::FacilityInspection::GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        if (packageName != "03JM1CC1FKTV1XF8LLAK33GZ6"
            && packageName != "AYOFNATHQWXWUMWFVMYXDQWOB")
        {
            continue;
        }

        const auto* actors = NativeApi::Functions().LevelActorsField.In(level);
        if (actors == nullptr || !InspectBackupGeneratorCellActors(self, actors))
        {
            return false;
        }
    }

    return true;
}

/** Denies door mutation unless the three cells containing persistent FE1 doors are unloaded. */
bool FE1Progression::ConfirmNoResidentFE1Doors(SDK::UWorld* world)
{
    if (world == nullptr || (*NativeApi::Functions().Mapped.WorldLevels.In(world)).Num() == 0)
    {
        return false;
    }

    for (SDK::ULevel* level : (*NativeApi::Functions().Mapped.WorldLevels.In(world)))
    {
        if (level == nullptr || (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) != world)
        {
            return false;
        }

        std::string packageName;
        if (!Replay::FacilityInspection::GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        const bool doorCell = packageName == "03JM1CC1FKTV1XF8LLAK33GZ6"
            || packageName == "AYOFNATHQWXWUMWFVMYXDQWOB"
            || packageName == "3805HNIVPJ4QZD0DISUJO4TOI";
        const auto* actors = doorCell
            ? NativeApi::Functions().LevelActorsField.In(level) : nullptr;
        if (doorCell && (actors == nullptr || !InspectFE1DoorCellActors(actors)))
        {
            return false;
        }
    }

    return true;
}

/** Searches only the supplied FE1 cell for a resident native door actor. */
bool FE1Progression::InspectFE1DoorCellActors(
    const UC::TArray<SDK::AActor*>* actors)
{
    if (actors == nullptr)
    {
        return false;
    }

    for (SDK::AActor* actor : *actors)
    {
        if (actor == nullptr)
        {
            continue;
        }

        if (actor->Class == nullptr || Replay::FacilityInspection::IsActorClass(actor, "CrMegamachineDoor"))
        {
            return false;
        }
    }

    return true;
}

/** Searches one validated FE1 level's actor array for the exact generator GUID. */
bool FE1Progression::InspectBackupGeneratorCellActors(
    IPluginSelf* self, const UC::TArray<SDK::AActor*>* actors)
{
    if (actors == nullptr)
    {
        return false;
    }

    for (SDK::AActor* actor : *actors)
    {
        if (actor == nullptr)
        {
            continue;
        }

        if (actor->Class == nullptr)
        {
            return false;
        }

        if (Replay::FacilityInspection::IsActorClass(actor, "CrMegamachineTimelineDevice"))
        {
            SDK::FGuid guid{};
            if (!Replay::FacilityInspection::ReadActorGuid(self, actor, "Guid", &guid)
                || Replay::TimelineDeviceRegeneration::MatchesGuid(guid, Replay::FE1DeviceTargets::BackupGenerator))
            {
                return false;
            }
        }
    }

    return true;
}

/** Classifies only local progression states that native save records distinguish reliably. */
FE1Progression::SavedProgressionClassification FE1Progression::ClassifySavedProgression(
    SDK::UWorld* world)
{
    auto* gameState = world == nullptr ? nullptr
        : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::ECrMegamachineState nativeState = SDK::ECrMegamachineState::Undefined;
    if (gameState == nullptr || !NativeApi::ReadForgottenEngineState(world, &nativeState))
    {
        LOG_INFO("Replay: FE1 save progression evidence unavailable: gameState = %s, nativeGlobal = unavailable, readiness = experience load complete",
            gameState == nullptr ? "unavailable" : "available");
        return SavedProgressionClassification::Unknown;
    }
    auto* helper = REPLAY_MAPPED_VALUE(GameStateForgottenEngineHelper, gameState,
        SDK::ACrForgottenEngineReplicationHelper*);
    if (helper == nullptr)
    {
        LOG_INFO("Replay: FE1 save progression evidence unavailable: nativeGlobal = %s, replicatedGlobal = unavailable, readiness = experience load complete",
            MegamachineStateName(nativeState));
        return SavedProgressionClassification::Unknown;
    }
    const SDK::ECrMegamachineState replicatedState = REPLAY_MAPPED_VALUE(
        ForgottenEngineState, helper,
        decltype(SDK::ACrForgottenEngineReplicationHelper::ForgottenEngineState));
    std::int32_t radiation = -1;
    const bool radiationAvailable = ReadNativeRadiationLevel(world, &radiation);
    if (!radiationAvailable)
    {
        LOG_INFO("Replay: FE1 save progression remains unknown: nativeGlobal = %s, replicatedGlobal = %s, nativeRadiation = unavailable, readiness = experience load complete",
            MegamachineStateName(nativeState), MegamachineStateName(replicatedState));
        return SavedProgressionClassification::Unknown;
    }
    if (replicatedState != nativeState)
    {
        LOG_INFO("Replay: FE1 save progression remains unknown: nativeGlobal = %s, replicatedGlobal = %s, nativeRadiation = %d, readiness = experience load complete",
            MegamachineStateName(nativeState), MegamachineStateName(replicatedState),
            radiation);
        return SavedProgressionClassification::Unknown;
    }
    if (nativeState == SDK::ECrMegamachineState::Inactive)
    {
        return ClassifyInactiveSavedProgression(gameState, radiation);
    }
    if (nativeState != SDK::ECrMegamachineState::Active)
    {
        return SavedProgressionClassification::Unknown;
    }
    return ClassifyActiveSavedProgression(world, gameState, radiation);
}

/** Requires native Active and the exact activated Running station record. */
FE1Progression::SavedProgressionClassification
FE1Progression::ClassifyActiveSavedProgression(SDK::UWorld* world,
    SDK::ACrGameStateBase* gameState, std::int32_t radiation)
{
    SDK::FMegamachineTimelineDeviceSaveData* stationRecord = nullptr;
    const bool stationRecordAvailable = ReadStationRecord(gameState, &stationRecord)
        && stationRecord != nullptr;
    const bool completedStation = stationRecordAvailable
        && IsCompletedStationRecord(world, *stationRecord);
    const auto classification = completedStation
        ? SavedProgressionClassification::CompletedLocalPlaythrough
        : SavedProgressionClassification::Unknown;
    const char* stationState = stationRecordAvailable
        ? TimelineDeviceStateName(static_cast<std::int32_t>(
            REPLAY_MAPPED_VALUE(TimelineDeviceState, stationRecord,
                decltype(SDK::FMegamachineTimelineDeviceSaveData::State))))
        : "unavailable";
    const bool stationActivated = stationRecordAvailable
        && REPLAY_MAPPED_VALUE(TimelineDeviceActivated, stationRecord,
            decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated));
    LOG_INFO("Replay: FE1 active save evidence: nativeGlobal = Active, replicatedGlobal = Active, nativeRadiation = %d, stationRecord = %s, stationState = %s, stationActivated = %s, nativeClassification = %s, readiness = experience load complete",
        radiation, stationRecordAvailable ? "present" : "absent", stationState,
        stationRecordAvailable ? (stationActivated ? "yes" : "no") : "unavailable",
        SavedProgressionClassificationName(classification));
    return classification;
}

/** Uses the native radiation value; an absent station record is not a completion claim. */
FE1Progression::SavedProgressionClassification
FE1Progression::ClassifyInactiveSavedProgression(
    SDK::ACrGameStateBase* gameState, std::int32_t radiation)
{
    using DeviceState = decltype(SDK::FMegamachineTimelineDeviceSaveData::State);
    SDK::FMegamachineTimelineDeviceSaveData* stationRecord = nullptr;
    const bool stationRecordAvailable = ReadStationRecord(gameState, &stationRecord)
        && stationRecord != nullptr;
    const bool stationClaimsCompletion = stationRecordAvailable
        && REPLAY_MAPPED_VALUE(TimelineDeviceState, stationRecord, DeviceState)
            == DeviceState::Running
        && REPLAY_MAPPED_VALUE(TimelineDeviceActivated, stationRecord,
            decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated));
    const auto stationState = stationRecordAvailable
        ? REPLAY_MAPPED_VALUE(TimelineDeviceState, stationRecord, DeviceState)
        : DeviceState{};
    const char* stationStateName = stationRecordAvailable
        ? TimelineDeviceStateName(static_cast<std::int32_t>(stationState))
        : "unavailable";
    const bool stationActivated = stationRecordAvailable
        && REPLAY_MAPPED_VALUE(TimelineDeviceActivated, stationRecord,
            decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated));
    LOG_INFO("Replay: FE1 inactive save evidence: nativeGlobal = Inactive, replicatedGlobal = Inactive, nativeRadiation = %d, stationRecord = %s, stationState = %s, stationActivated = %s, readiness = experience load complete",
        radiation, stationRecordAvailable ? "present" : "absent", stationStateName,
        stationRecordAvailable ? (stationActivated ? "yes" : "no") : "unavailable");
    return FE1CompletedSavePolicy::ClassifyInactiveProgression(true, true,
        radiation, stationClaimsCompletion);
}

/** Reads the native radiation field through the shared reflected subsystem lookup. */
bool FE1Progression::ReadNativeRadiationLevel(SDK::UWorld* world,
    std::int32_t* radiation)
{
    if (world == nullptr || radiation == nullptr || !NativeApi::IsReady())
    {
        return false;
    }
    SDK::UClass* subsystemClass = SDK::UCrRadiationBordersSubsystem::StaticClass();
    auto* subsystem = static_cast<SDK::UCrRadiationBordersSubsystem*>(
        NativeApi::GetWorldSubsystem(world, subsystemClass));
    if (subsystem == nullptr)
    {
        return false;
    }
    *radiation = *NativeApi::Functions().Mapped.RadiationBordersCurrentLevel.In(subsystem);
    return true;
}

/** Returns the semantic name of one native save classification. */
const char* FE1Progression::SavedProgressionClassificationName(
    SavedProgressionClassification classification)
{
    switch (classification)
    {
    case SavedProgressionClassification::OriginalProgression:
        return "OriginalProgression";
    case SavedProgressionClassification::CompletedLocalPlaythrough:
        return "CompletedLocalPlaythrough";
    case SavedProgressionClassification::RegeneratedProgression:
        return "RegeneratedProgression";
    default:
        return "Unknown";
    }
}

/** Returns the semantic name of one popup and reward classification. */
const char* FE1Progression::PresentationClassificationName(
    CompletionMessageClassification classification)
{
    switch (classification)
    {
    case CompletionMessageClassification::FirstPlaythrough:
        return "FirstPlaythrough";
    case CompletionMessageClassification::SubsequentPlaythrough:
        return "SubsequentPlaythrough";
    default:
        return "Unknown";
    }
}

/** Returns the semantic name of a native global progression state. */
const char* FE1Progression::MegamachineStateName(SDK::ECrMegamachineState state)
{
    switch (state)
    {
    case SDK::ECrMegamachineState::Inactive:
        return "Inactive";
    case SDK::ECrMegamachineState::Active:
        return "Active";
    default:
        return "Unknown";
    }
}

/** Returns the semantic name of a native timeline-device state value. */
const char* FE1Progression::TimelineDeviceStateName(std::int32_t state)
{
    switch (static_cast<SDK::ECrMegamachineDeviceState>(state))
    {
    case SDK::ECrMegamachineDeviceState::MissingParts:
        return "MissingParts";
    case SDK::ECrMegamachineDeviceState::ReadyToStart:
        return "ReadyToStart";
    case SDK::ECrMegamachineDeviceState::Starting:
        return "Starting";
    case SDK::ECrMegamachineDeviceState::AlienFormDetected:
        return "AlienFormDetected";
    case SDK::ECrMegamachineDeviceState::Running:
        return "Running";
    default:
        return "Unknown";
    }
}

/** Requires native Active and the exact activated Running station record. */
bool FE1Progression::IsCompletedStationRecord(SDK::UWorld* world,
    const SDK::FMegamachineTimelineDeviceSaveData& record)
{
    return HasCompletedStationEvidence(world, &record, false);
}

/** Reads the current Control Station record for shared native reset preflight. */
bool FE1Progression::HasCurrentCompletedNativeState(SDK::UWorld* world)
{
    auto* gameState = world == nullptr ? nullptr
        : static_cast<SDK::ACrGameStateBase*>(
            (*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    if (gameState != nullptr)
    {
        ReadStationRecord(gameState, &record);
    }
    return HasCompletedStationEvidence(world, record, true);
}

/** Evaluates native and replicated completion inputs once for classification or preflight. */
bool FE1Progression::HasCompletedStationEvidence(SDK::UWorld* world,
    const SDK::FMegamachineTimelineDeviceSaveData* record,
    bool reportCurrentEvidence)
{
    auto* gameState = world == nullptr ? nullptr
        : static_cast<SDK::ACrGameStateBase*>(
            (*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::FMegamachineTimelineDeviceSaveData* currentRecord = nullptr;
    const bool stationRecordAvailable = gameState != nullptr
        && ReadStationRecord(gameState, &currentRecord) && currentRecord != nullptr;
    const bool exactRecord = stationRecordAvailable && record == currentRecord;
    SDK::ECrMegamachineState nativeState = SDK::ECrMegamachineState::Undefined;
    auto* helper = gameState != nullptr
        ? REPLAY_MAPPED_VALUE(GameStateForgottenEngineHelper,
            gameState, SDK::ACrForgottenEngineReplicationHelper*)
        : nullptr;
    const bool nativeStateKnown = world != nullptr
        && NativeApi::ReadForgottenEngineState(world, &nativeState);
    const auto replicatedState = helper != nullptr
        ? REPLAY_MAPPED_VALUE(ForgottenEngineState, helper,
            decltype(SDK::ACrForgottenEngineReplicationHelper::ForgottenEngineState))
        : SDK::ECrMegamachineState::Undefined;
    using DeviceState = decltype(SDK::FMegamachineTimelineDeviceSaveData::State);
    const DeviceState stationState = stationRecordAvailable
        ? REPLAY_MAPPED_VALUE(TimelineDeviceState, currentRecord, DeviceState)
        : static_cast<DeviceState>(-1);
    const bool activated = stationRecordAvailable
        && REPLAY_MAPPED_VALUE(TimelineDeviceActivated, currentRecord,
            decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated));
    const bool nativeCompleted = FE1CompletedSavePolicy::ClassifyCompletedSave(
        nativeStateKnown && nativeState == SDK::ECrMegamachineState::Active,
        exactRecord, stationState, activated)
        == SavedProgressionClassification::CompletedLocalPlaythrough;
    const bool completed = nativeCompleted && helper != nullptr
        && replicatedState == SDK::ECrMegamachineState::Active;

    if (reportCurrentEvidence)
    {
        ReportCurrentNativeCompletionEvidence(completed, nativeStateKnown,
            nativeState, helper != nullptr, replicatedState,
            stationRecordAvailable, exactRecord,
            static_cast<std::int32_t>(stationState), activated);
    }

    return completed;
}

/** Logs the current native state separately from startup classification and presentation. */
void FE1Progression::ReportCurrentNativeCompletionEvidence(bool completed,
    bool nativeStateKnown, SDK::ECrMegamachineState nativeState,
    bool replicatedStateKnown, SDK::ECrMegamachineState replicatedState,
    bool stationRecordAvailable, bool exactRecord,
    std::int32_t stationState, bool activated)
{
    const char* nativeGlobalName = nativeStateKnown
        ? MegamachineStateName(nativeState) : "unavailable";
    const char* replicatedGlobalName = replicatedStateKnown
        ? MegamachineStateName(replicatedState) : "unavailable";
    const char* stationRecordName = !stationRecordAvailable ? "absent"
        : exactRecord ? "present" : "changed";
    const char* stationStateName = stationRecordAvailable
        ? TimelineDeviceStateName(stationState) : "unavailable";
    LOG_INFO("Replay: FE1 current native completion preflight %s: nativeGlobal = %s, replicatedGlobal = %s, stationRecord = %s, stationState = %s, stationActivated = %s",
        completed ? "accepted" : "rejected", nativeGlobalName,
        replicatedGlobalName, stationRecordName, stationStateName,
        stationRecordAvailable ? (activated ? "yes" : "no") : "unavailable");
}

/** Matches captured native state to one original, current replay, or resumed completion. */
bool FE1Progression::MatchesCapturedLocalCompletion(const FacilityRuntimeState& state,
    const SDK::ACrMegamachineMainEngine* station, bool currentGlobalActive)
{
    const auto classification = static_cast<CompletionMessageClassification>(
        state.LocalCompletionPriorClassification);
    return FE1CompletedSavePolicy::AcceptNativeCompletion(classification,
        state.LocalCompletionPriorWorldLoadIdentity == state.WorldLoadIdentity,
        state.LocalCompletionPriorAttemptIdentity == state.RegenerationAttemptIdentity,
        state.VacancyCycleComplete,
        !state.LocalCompletionPriorGlobalCompletionKnown
            || state.LocalCompletionPriorGlobalCompletionActive,
        currentGlobalActive,
        station == nullptr || station->bIsLoading);
}

/** Commits the cycle at the accepted native completion boundary. */
void FE1Progression::CommitNativeCompletionCycle(FacilityRuntimeState& state,
    SDK::UWorld* world)
{
    const std::uint64_t attemptIdentity = state.LocalCompletionPriorAttemptIdentity;
    const bool cycleMarked = FacilityVacancyLifecycle::MarkCycleComplete(
        state, world, attemptIdentity);
    state.LocalCompletionPriorGlobalCompletionKnown = false;
    if (cycleMarked)
    {
        state.CompletedSaveAdmissionEligible = false;
        state.PlaythroughClassification = static_cast<CompletionMessageClassification>(
            state.LocalCompletionPriorClassification);
        state.ProgressionClassificationInitialized = true;
        state.PlaythroughClassificationWorld = world;
        LOG_INFO("Replay: FE1 native completion accepted: attemptIdentity = %llu",
            static_cast<unsigned long long>(attemptIdentity));
    }
}

/** Requires authority and the startup classification captured at readiness. */
bool FE1Progression::IsStartupCompletedSaveEligible(SDK::UWorld* world)
{
    auto* gameState = world == nullptr ? nullptr
        : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    const SDK::ENetRole role = gameState == nullptr
        ? SDK::ENetRole::ROLE_None : (*NativeApi::Functions().Mapped.ActorRole.In(gameState));
    const FacilityRuntimeState& facilityState = FE1Facility::RuntimeState();
    const bool authoritative = role == SDK::ENetRole::ROLE_Authority;
    const bool eligible = FE1CompletedSavePolicy::IsStartupCompletedSaveEligible(
        facilityState.CompletedSaveAdmissionEligible, authoritative,
        facilityState.ProgressionClassificationInitialized,
        facilityState.PlaythroughClassificationWorld == world);
    LOG_INFO("Replay: FE1 startup completed save admission %s: startupEligibility = %s, presentation = %s, authority = %s, classificationReady = %s, sameWorld = %s",
        eligible ? "accepted" : "rejected", facilityState.CompletedSaveAdmissionEligible ? "yes" : "no",
        PresentationClassificationName(facilityState.PlaythroughClassification),
        authoritative ? "yes" : "no",
        facilityState.ProgressionClassificationInitialized ? "yes" : "no",
        facilityState.PlaythroughClassificationWorld == world ? "yes" : "no");

    return eligible;
}

/** Requires temporary aggregate occupancy and authored-cell conditions before reset admission. */
bool FE1Progression::IsCompletedSaveAdmissionReady(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    const AggregateOccupancySnapshot occupancy = FacilityOccupancy::ReadAggregate(
        world, FE1Facility::Definition());
    if (!FacilityOccupancy::CanAuthorizeRegeneration(occupancy.RosterComplete,
        occupancy.Classification, PlayerRestorationService::HasPendingRestoration(world)))
    {
        facilityState.SaveLoadAdmissionDeferred = true;
        LOG_INFO("Replay: Completed save regeneration deferred until aggregate occupancy is authoritatively Outside");
        return false;
    }

    if (!AreResetRelevantCellsUnloaded(world))
    {
        facilityState.SaveLoadAdmissionDeferred = true;
        LOG_INFO("Replay: Completed save regeneration deferred until all FE1 reset cells unload");
        return false;
    }

    facilityState.SaveLoadAdmissionDeferred = false;
    return true;
}

/** Rechecks only the exact Mass inventory that caused a retryable preflight deferral. */
bool FE1Progression::IsDeferredFoundableRepresentationReady(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    if (!facilityState.FoundableRepresentationRetryPending)
    {
        return true;
    }

    const auto status = FoundableRegeneration::CheckResidentRepresentation(world,
        facilityState.FoundableRepresentationSpawnerGuid,
        facilityState.FoundableRepresentationPersistentId,
        facilityState.FoundableRepresentationUsesInputContainer);
    if (status != FoundableRegeneration::ResidentRepresentationStatus::Retired)
    {
        return false;
    }

    facilityState.FoundableRepresentationRetryPending = false;
    facilityState.FoundableRepresentationPersistentId = 0;
    facilityState.FoundableRepresentationSpawnerGuid = {};
    facilityState.FoundableRepresentationUsesInputContainer = false;
    return true;
}

/** Wakes the completed-save request through its existing game-thread continuation. */
void FE1Progression::QueueDeferredFoundableSaveLoad(FacilityRuntimeState& facilityState)
{
    LOG_INFO("Replay: Deferred foundable preflight resumed after its native storage representation retired");
    facilityState.SaveLoadAdmissionDeferred = false;
    StartPendingSaveLoadRearm();
}

/** Reads global completion from the existing GameState replication helper. */
bool FE1Progression::IsForgottenEngineActive(SDK::ACrGameStateBase* gameState,
    bool* active)
{
    if (active == nullptr || gameState == nullptr
        || REPLAY_MAPPED_VALUE(GameStateForgottenEngineHelper, gameState, SDK::ACrForgottenEngineReplicationHelper*) == nullptr)
    {
        return false;
    }

    *active = REPLAY_MAPPED_VALUE(ForgottenEngineState, REPLAY_MAPPED_VALUE(GameStateForgottenEngineHelper, gameState, SDK::ACrForgottenEngineReplicationHelper*), decltype(SDK::ACrForgottenEngineReplicationHelper::ForgottenEngineState))
        == SDK::ECrMegamachineState::Active;
    return true;
}

/** Finds the selected timeline record without adding or recreating a save entry. */
bool FE1Progression::ReadStationRecord(SDK::ACrGameStateBase* gameState,
    SDK::FMegamachineTimelineDeviceSaveData** record)
{
    if (record == nullptr || gameState == nullptr)
    {
        return false;
    }

    SDK::FGuid stationGuid{};
    stationGuid.A = static_cast<std::int32_t>(0xF1406BABu);
    stationGuid.B = static_cast<std::int32_t>(0x4354DEA6u);
    stationGuid.C = static_cast<std::int32_t>(0x91B4FA9Fu);
    stationGuid.D = static_cast<std::int32_t>(0xE5D0CD88u);
    auto entry = REPLAY_MAPPED_VALUE(MegamachineTimelineDevices, gameState, decltype(SDK::ACrGameStateBase::MegamachineTimelineDevices)).Find(stationGuid, Replay::FacilityInspection::EqualGuid);
    if (entry == end(REPLAY_MAPPED_VALUE(MegamachineTimelineDevices, gameState, decltype(SDK::ACrGameStateBase::MegamachineTimelineDevices))))
    {
        return false;
    }

    *record = &entry->Value();
    return true;
}

/** Limits replay card denial to the three FE1 card doors before powered entrance access. */
bool FE1Progression::ShouldRestrictRedKeycardShortcut(
    const SDK::ACrMegamachineDoor* door)
{
    if (door == nullptr || FacilityLifecycle::RuntimeSelf() == nullptr)
    {
        return false;
    }

#ifdef _DEBUG
    if (ReplayConfig::ReadDisableDoorResets(FacilityLifecycle::RuntimeSelf()))
    {
        return false;
    }
#endif

    SDK::UWorld* world = FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf());
    return IsRedKeycardShortcutGuid(door->Guid)
        && IsRedKeycardReplayArmed(world)
        && !IsControlCenterEntranceOpened(world);
}

/** Matches the three verified FE1 RedKeycard shortcut and Tech Stations doors. */
bool FE1Progression::IsRedKeycardShortcutGuid(const SDK::FGuid& guid)
{
    return GetRedKeycardShortcutIndex(guid) >= 0;
}

/** Returns the fixed slot for one of the three exact FE1 RedKeycard door GUIDs.
 * @param guid Native persistent identity being matched.
 * @return Slot 0-2 for a selected door, or -1 when the GUID is unrelated.
 */
int32_t FE1Progression::GetRedKeycardShortcutIndex(const SDK::FGuid& guid)
{
    const std::uint32_t guidA = static_cast<std::uint32_t>(guid.A);
    const std::uint32_t guidB = static_cast<std::uint32_t>(guid.B);
    const std::uint32_t guidC = static_cast<std::uint32_t>(guid.C);
    const std::uint32_t guidD = static_cast<std::uint32_t>(guid.D);
    if (guidA == 0x53A59276u && guidB == 0x43619895u
            && guidC == 0x1A646899u && guidD == 0xF7910F14u)
    {
        return 0;
    }

    if (guidA == 0x67ADD916u && guidB == 0x471E88C5u
        && guidC == 0x31D60994u && guidD == 0xE42C44C0u)
    {
        return 1;
    }

    if (guidA == 0x7BAED904u && guidB == 0x4523A8E5u
        && guidC == 0x3011F4B5u && guidD == 0x162A6C87u)
    {
        return 2;
    }

    return -1;
}

/** Uses the cached subsequent classification without polling native progression. */
bool FE1Progression::IsRedKeycardReplayArmed(SDK::UWorld* world)
{
    auto* gameState = world == nullptr ? nullptr
        : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    if (world == nullptr || !GameplayAuthorityService::AllowsGameplayMutation(world)
        || gameState == nullptr
        || (*NativeApi::Functions().Mapped.ActorRole.In(gameState)) != SDK::ENetRole::ROLE_Authority
        || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf()))
    {
        return false;
    }


    const FacilityRuntimeState& state = FE1Facility::RuntimeState();
    return state.VacancyWorld == world && !state.VacancyCycleComplete
        && ReadPlaythroughClassification(world)
            == CompletionMessageClassification::SubsequentPlaythrough;
}

/** Reads the persistent historical-open bit, then the validated resident actor if needed. */
bool FE1Progression::IsControlCenterEntranceOpened(SDK::UWorld* world)
{
    auto* gameState = world == nullptr ? nullptr
        : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    if (gameState == nullptr)
    {
        return false;
    }

    SDK::FGuid entranceGuid{};
    entranceGuid.A = static_cast<std::int32_t>(0xE3981523u);
    entranceGuid.B = static_cast<std::int32_t>(0x4CA1BD94u);
    entranceGuid.C = static_cast<std::int32_t>(0x176167A4u);
    entranceGuid.D = static_cast<std::int32_t>(0x7100C537u);
    auto entry = REPLAY_MAPPED_VALUE(MegamachineDoors, gameState, decltype(SDK::ACrGameStateBase::MegamachineDoors)).Find(entranceGuid, Replay::FacilityInspection::EqualGuid);
    if (entry != end(REPLAY_MAPPED_VALUE(MegamachineDoors, gameState, decltype(SDK::ACrGameStateBase::MegamachineDoors))) && REPLAY_MAPPED_VALUE(DoorSaveWasOpened, &entry->Value(), decltype(SDK::FMegamachineDoorSaveData::bWasOpened)))
    {
        return true;
    }

    SDK::ACrMegamachineDoor* entrance = nullptr;
    bool wasOpened = false;
    return FindResidentPoweredEntrance(world, &entrance)
        && ReadLiveDoorWasOpened(entrance, &wasOpened) && wasOpened;
}

/** Reads the matched live historical-open byte from a currently validated door actor.
 * @param door The borrowed actor returned by the resident FE1 lookup.
 * @param wasOpened Receives the native historical-open flag when the binding is valid.
 * @return True when the field contract is resolved and the value was read.
 */
bool FE1Progression::ReadLiveDoorWasOpened(
    const SDK::ACrMegamachineDoor* door, bool* wasOpened)
{
    if (door == nullptr || wasOpened == nullptr || door->Class == nullptr
        || !Replay::FacilityInspection::IsActorClass(door, "CrMegamachineDoor")
        || Replay::NativeApi::Functions().LiveDoorClassSize < sizeof(bool)
        || Replay::NativeApi::Functions().LiveDoorWasOpened.Offset < 0
        || static_cast<std::uint32_t>(Replay::NativeApi::Functions().LiveDoorWasOpened.Offset)
            > Replay::NativeApi::Functions().LiveDoorClassSize - sizeof(bool))
    {
        return false;
    }

    const auto* actorBytes = reinterpret_cast<const std::uint8_t*>(door);
    const auto fieldOffset = static_cast<std::uint32_t>(Replay::NativeApi::Functions().LiveDoorWasOpened.Offset);
    *wasOpened = actorBytes[fieldOffset] != 0;
    return true;
}

#ifdef _DEBUG
/** Reads persistent and live entrance evidence for one exact card decision without using it.
 * @param queriedDoor Exact native card door currently being validated by the existing hook.
 * @param restrictionActive The already-computed Replay decision, used only in diagnostics.
 * @param snapshot Receives scalar door and entrance state; no actor reference is retained.
 */
void FE1Progression::CollectRedKeycardDiagnosticEvidence(
    SDK::ACrMegamachineDoor* queriedDoor, bool restrictionActive,
    RedKeycardDiagnosticSnapshot* snapshot)
{
    if (queriedDoor == nullptr || snapshot == nullptr)
    {
        return;
    }

    snapshot->valid = true;
    snapshot->restrictionActive = restrictionActive;
    snapshot->queriedDoorState = static_cast<std::int8_t>(queriedDoor->GetState());
    SDK::UWorld* world = FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf());
    if (world == nullptr || (*NativeApi::Functions().Mapped.WorldGameState.In(world)) == nullptr)
    {
        return;
    }

    auto* gameState = static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::FGuid entranceGuid{};
    entranceGuid.A = static_cast<std::int32_t>(0xE3981523u);
    entranceGuid.B = static_cast<std::int32_t>(0x4CA1BD94u);
    entranceGuid.C = static_cast<std::int32_t>(0x176167A4u);
    entranceGuid.D = static_cast<std::int32_t>(0x7100C537u);
    auto entry = REPLAY_MAPPED_VALUE(MegamachineDoors, gameState, decltype(SDK::ACrGameStateBase::MegamachineDoors)).Find(entranceGuid, Replay::FacilityInspection::EqualGuid);
    snapshot->persistentRecord = entry == end(REPLAY_MAPPED_VALUE(MegamachineDoors, gameState, decltype(SDK::ACrGameStateBase::MegamachineDoors))) ? 0 : 1;
    if (entry != end(REPLAY_MAPPED_VALUE(MegamachineDoors, gameState, decltype(SDK::ACrGameStateBase::MegamachineDoors))))
    {
        snapshot->savedWasOpened = REPLAY_MAPPED_VALUE(DoorSaveWasOpened, &entry->Value(), decltype(SDK::FMegamachineDoorSaveData::bWasOpened)) ? 1 : 0;
    }

    SDK::ACrMegamachineDoor* entrance = nullptr;
    if (!FindResidentPoweredEntrance(world, &entrance))
    {
        snapshot->entranceActorResident = 0;
        return;
    }

    snapshot->entranceActorResident = 1;
    snapshot->entranceState = static_cast<std::int8_t>(entrance->GetState());
    bool liveWasOpened = false;
    if (ReadLiveDoorWasOpened(entrance, &liveWasOpened))
    {
        snapshot->liveWasOpened = liveWasOpened ? 1 : 0;
    }
}
#endif


/** Finds the unique powered entrance only in its verified resident FE1 cell.
 * @param world Current authoritative world supplied by the existing hook path.
 * @param entrance Receives a borrowed actor pointer valid only for this call chain.
 * @return True only when exactly one matching actor is resident in the verified cell.
 */
bool FE1Progression::FindResidentPoweredEntrance(SDK::UWorld* world,
    SDK::ACrMegamachineDoor** entrance)
{
    SDK::UWorld* currentWorld = FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf());
    if (world == nullptr || world != currentWorld || entrance == nullptr)
    {
        return false;
    }

    *entrance = nullptr;
    std::size_t matches = 0;
    for (SDK::ULevel* level : (*NativeApi::Functions().Mapped.WorldLevels.In(world)))
    {
        FindPoweredEntranceInLevel(world, level, entrance, &matches);
    }

    if (matches != 1)
    {
        *entrance = nullptr;
        return false;
    }

    return true;
}


/** Confirms cell membership and actor identity before exposing a borrowed entrance pointer.
 * @param world Current world whose level list is inspected.
 * @param level One level already supplied by that world's loaded level array.
 * @param entrance Receives the exact matching actor if found.
 * @param matches Counts exact entrance GUID matches across inspected levels.
 */
void FE1Progression::FindPoweredEntranceInLevel(SDK::UWorld* world,
    SDK::ULevel* level, SDK::ACrMegamachineDoor** entrance, std::size_t* matches)
{
    std::string packageName;
    if (world == nullptr || level == nullptr || entrance == nullptr || matches == nullptr
        || !Replay::FacilityInspection::IsLevelResidentInWorld(world, level)
        || !Replay::FacilityInspection::GetLevelCellPackageName(level, &packageName)
        || packageName != "03JM1CC1FKTV1XF8LLAK33GZ6")
    {
        return;
    }

    SDK::FGuid entranceGuid{};
    entranceGuid.A = static_cast<std::int32_t>(0xE3981523u);
    entranceGuid.B = static_cast<std::int32_t>(0x4CA1BD94u);
    entranceGuid.C = static_cast<std::int32_t>(0x176167A4u);
    entranceGuid.D = static_cast<std::int32_t>(0x7100C537u);
    const auto* actors = NativeApi::Functions().LevelActorsField.In(level);
    if (actors == nullptr)
    {
        return;
    }
    for (int32_t index = 0; index < actors->Num(); ++index)
    {
        SDK::AActor* actor = actors->operator[](index);
        if (actor == nullptr || actor->Class == nullptr
            || !Replay::FacilityInspection::IsActorClass(actor, "CrMegamachineDoor"))
        {
            continue;
        }

        auto* candidate = static_cast<SDK::ACrMegamachineDoor*>(actor);
        if (!Replay::FacilityInspection::EqualGuid(candidate->Guid, entranceGuid))
        {
            continue;
        }

        ++*matches;
        *entrance = candidate;
    }
}


#ifdef _DEBUG
/** Emits one line per changed observation for the selected FE1 card door.
 * @param doorIndex Fixed slot corresponding to one of the three exact card-door GUIDs.
 * @param snapshot Scalar decision and state values to compare and report.
 */
void FE1Progression::ReportRedKeycardDiagnostic(int32_t doorIndex,
    const RedKeycardDiagnosticSnapshot& snapshot)
{
    if (doorIndex < 0 || doorIndex >= static_cast<int32_t>(_lastRedKeycardDiagnostics.size()))
    {
        return;
    }

    auto& previous = _lastRedKeycardDiagnostics[doorIndex];
    if (previous.valid && previous.restrictionActive == snapshot.restrictionActive
        && previous.persistentRecord == snapshot.persistentRecord
        && previous.savedWasOpened == snapshot.savedWasOpened
        && previous.entranceActorResident == snapshot.entranceActorResident
        && previous.liveWasOpened == snapshot.liveWasOpened
        && previous.entranceState == snapshot.entranceState
        && previous.queriedDoorState == snapshot.queriedDoorState
        && previous.nativeValidationCalled == snapshot.nativeValidationCalled
        && previous.nativeValidationResult == snapshot.nativeValidationResult)
    {
        return;
    }

    previous = snapshot;
    const char* doorGuids[]{
        "53A59276-43619895-1A646899-F7910F14",
        "67ADD916-471E88C5-31D60994-E42C44C0",
        "7BAED904-4523A8E5-3011F4B5-162A6C87"
    };
    LOG_INFO("Replay: FE1 Red Keycard decision: door = %s, replay = %s, entranceRecord = %d, savedWasOpened = %d, entranceResident = %d, liveWasOpened = %d, entranceState = %d, queriedDoorState = %d, nativeValidation = %s, result = %d",
        doorGuids[doorIndex], snapshot.restrictionActive ? "denied" : "forwarded",
        snapshot.persistentRecord, snapshot.savedWasOpened,
        snapshot.entranceActorResident, snapshot.liveWasOpened,
        snapshot.entranceState, snapshot.queriedDoorState,
        snapshot.nativeValidationCalled == 1 ? "forwarded" : "not called",
        snapshot.nativeValidationResult);
}
#endif


#ifdef _DEBUG
/** Clears and invalidates the pending native creation timer for an exact Debug target. */
void FE1Progression::SuppressNonEventSpawner(SDK::ACrAISpawner* spawner, SDK::UWorld* world,
    const SDK::FGuid& spawnerGuid)
{
    if (!ReplayConfig::IsEnabled() || !FE1SpawnerCatalog::IsNonFinaleAlienSpawnerGuid(static_cast<std::uint32_t>(spawnerGuid.A),
        static_cast<std::uint32_t>(spawnerGuid.B), static_cast<std::uint32_t>(spawnerGuid.C),
        static_cast<std::uint32_t>(spawnerGuid.D)) || world == nullptr || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || !GameplayAuthorityService::AllowsGameplayMutation(world)
        || (*NativeApi::Functions().Mapped.ActorRole.In(spawner)) != SDK::ENetRole::ROLE_Authority
        || !Replay::FacilityInspection::IsActorClass(spawner, "AbstractMassEnemySpawner")
        || !ReplayConfig::ReadDisableCommonAliens(FacilityLifecycle::RuntimeSelf()))
    {
        return;
    }

    auto* massSpawner = static_cast<SDK::AAbstractMassEnemySpawner*>(spawner);
    auto& timer = REPLAY_MAPPED_VALUE(SpawnerTimer, massSpawner,
        decltype(SDK::AAbstractMassEnemySpawner::CreateMassEntityTimer));
    if (timer.Handle == 0)
    {
        return;
    }
    void* manager = Replay::NativeApi::Functions().GetWorldTimerManager(world);
    if (manager != nullptr && Replay::NativeApi::Functions().FindTimer(manager, timer) != nullptr)
    {
        Replay::NativeApi::Functions().ClearTimer(manager, timer);
        timer.Handle = 0;
        if (!_debugSuppressionReported)
        {
            _debugSuppressionReported = true;
            LOG_INFO("Replay: Debug alien suppression cancelled the first native creation timer for a verified ordinary FE1 spawner, all 110 verified ordinary targets are eligible and timeline owned finale targets remain excluded");
        }
    }
}
#endif


/** Observes one native spawner after checking class, admitted world, and bounds. */
void FE1Progression::ObserveFacilitySpawnerBeginPlay(SDK::AActor* actor)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (!IsNativeSpawnerActor(actor))
    {
        return;
    }

    SDK::ULevel* actorLevel = actor->GetLevel();
    if (actorLevel == nullptr)
    {
        return;
    }

    auto* spawner = static_cast<SDK::ACrAISpawner*>(actor);
    SDK::FGuid spawnerGuid{};
    if (!Replay::FacilityInspection::ReadSpawnerGuid(spawner, &spawnerGuid))
    {
        return;
    }

    SDK::UWorld* actorWorld = (*NativeApi::Functions().Mapped.LevelOwningWorld.In(actorLevel));
#ifdef _DEBUG
    SuppressNonEventSpawner(spawner, actorWorld, spawnerGuid);
#endif
    if (facilityState.PendingRearmWorld != nullptr && actorWorld == facilityState.PendingRearmWorld
        && FE1SpawnerCatalog::ContainsGuid(static_cast<std::uint32_t>(spawnerGuid.A),
            static_cast<std::uint32_t>(spawnerGuid.B), static_cast<std::uint32_t>(spawnerGuid.C),
            static_cast<std::uint32_t>(spawnerGuid.D)))
    {
        RecordObservedSpawnerGuid(spawnerGuid);
    }

    ObserveEligibleSpawner(actor, actorWorld, spawnerGuid);
}

/** Resolves CrAISpawner once through resident hash lookup, then compares class pointers. */
bool FE1Progression::IsNativeSpawnerActor(const SDK::AActor* actor)
{
    if (actor == nullptr || actor->Class == nullptr)
    {
        return false;
    }

    // Actor BeginPlay is reported for the whole streamed world. Resolve each distinct
    // class hierarchy once instead of walking it for every actor in a large save.
    const auto cached = g_nativeSpawnerClassMatches.find(actor->Class);
    if (cached != g_nativeSpawnerClassMatches.end())
    {
        if (cached->second.Identity.ObjectIndex == actor->Class->Index
            && NativeApi::Functions().FoundableWeakValid(&cached->second.Identity))
        {
            return cached->second.Matches;
        }

        g_nativeSpawnerClassMatches.erase(cached);
    }

    if (_aiSpawnerClass == nullptr)
    {
        IPluginSelf* self = FacilityLifecycle::RuntimeSelf();
        if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
            || !NativeApi::BindAssetLookup(*self->hooks->Engine))
        {
            const bool matches = Replay::FacilityInspection::IsActorClass(actor, "CrAISpawner");
            CacheNativeSpawnerClassMatch(actor->Class, matches);
            return matches;
        }

        const auto& lookup = NativeApi::AssetLookup();
        SDK::UPackage* package = lookup.FindPackageByName(nullptr, L"/Script/Chimera");
        if (package == nullptr)
        {
            const bool matches = Replay::FacilityInspection::IsActorClass(actor, "CrAISpawner");
            CacheNativeSpawnerClassMatch(actor->Class, matches);
            return matches;
        }

        _aiSpawnerClass = static_cast<SDK::UClass*>(
            lookup.FindObjectByName(nullptr, package, L"CrAISpawner", false));
        if (_aiSpawnerClass == nullptr)
        {
            const bool matches = Replay::FacilityInspection::IsActorClass(actor, "CrAISpawner");
            CacheNativeSpawnerClassMatch(actor->Class, matches);
            return matches;
        }
    }

    bool matches = false;
    for (SDK::UStruct* currentClass = actor->Class; currentClass != nullptr;
        currentClass = currentClass->SuperStruct)
    {
        if (currentClass == _aiSpawnerClass)
        {
            matches = true;
            break;
        }
    }

    CacheNativeSpawnerClassMatch(actor->Class, matches);
    return matches;
}

void FE1Progression::CacheNativeSpawnerClassMatch(const SDK::UStruct* classObject,
    bool matches)
{
    SDK::FWeakObjectPtr identity{};
    if (FacilityInspection::TryCaptureWeakIdentity(classObject, &identity))
    {
        g_nativeSpawnerClassMatches.emplace(classObject,
            NativeSpawnerClassMatch{identity, matches});
    }
}

void FE1Progression::ClearClassClassificationCache()
{
    g_nativeSpawnerClassMatches.clear();
    _aiSpawnerClass = nullptr;
}

void FE1Progression::ObserveEligibleSpawner(SDK::AActor* actor, SDK::UWorld* actorWorld,
    const SDK::FGuid& spawnerGuid)
{
    const auto& facilityState = FE1Facility::RuntimeState();
    if (facilityState.EligibleWorld == nullptr
        || facilityState.EligibleWorld != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || actorWorld != facilityState.EligibleWorld || !Replay::FE1Facility::ContainsActor(actor))
    {
        return;
    }

    ObserveUnresolvedIdentity(actor, spawnerGuid);
    ObserveResetSpawnerBeginPlay(actor, spawnerGuid);

    if (FE1SpawnerCatalog::ContainsGuid(static_cast<std::uint32_t>(spawnerGuid.A),
        static_cast<std::uint32_t>(spawnerGuid.B), static_cast<std::uint32_t>(spawnerGuid.C),
        static_cast<std::uint32_t>(spawnerGuid.D)) && !HasObservedSpawnerGuid(spawnerGuid))
    {
        RecordObservedSpawnerGuid(spawnerGuid);
    }
}

/** Logs the exact unresolved B vent and unattributed GUID as independent observations. */
void FE1Progression::ObserveUnresolvedIdentity(SDK::AActor* actor,
    const SDK::FGuid& spawnerGuid)
{
    const std::string actorName = actor->GetName();
    const bool isUnresolvedBVent = actorName.find(
        "BP_FE_MAILS_B_Vent_C_UAID_D85ED32CC0E6A92F02") != std::string::npos
        && actorName.find("_1167850435") != std::string::npos;
    SDK::FGuid unresolvedObservedGuid{};
    unresolvedObservedGuid.A = static_cast<std::int32_t>(0x0946DCBFu);
    unresolvedObservedGuid.B = static_cast<std::int32_t>(0x419A5747u);
    unresolvedObservedGuid.C = static_cast<std::int32_t>(0x504321A5u);
    unresolvedObservedGuid.D = static_cast<std::int32_t>(0xF862CC2Bu);
    const bool hasUnattributedObservedGuid = Replay::FacilityInspection::EqualGuid(spawnerGuid, unresolvedObservedGuid);
    if (!isUnresolvedBVent && !hasUnattributedObservedGuid)
    {
        return;
    }

    const SDK::FVector location = (*NativeApi::Functions().Mapped.ActorRootComponent.In(actor)) == nullptr
        ? SDK::FVector{} : (*NativeApi::Functions().Mapped.ActorRootComponent.In(actor))->K2_GetComponentLocation();
    LOG_INFO("Replay: Incidental %s observation: actor = %s, nativeGuid = %08X-%08X-%08X-%08X, position = (%.1f, %.1f, %.1f), records are not assumed related",
        isUnresolvedBVent ? "authored B vent" : "unattributed GUID",
        actor->GetFullName().c_str(), static_cast<unsigned int>(spawnerGuid.A),
        static_cast<unsigned int>(spawnerGuid.B), static_cast<unsigned int>(spawnerGuid.C),
        static_cast<unsigned int>(spawnerGuid.D), location.X, location.Y, location.Z);
}

/** Reports original native spawner initialization state only for successfully reset GUIDs. */
void FE1Progression::ObserveResetSpawnerBeginPlay(SDK::AActor* actor,
    const SDK::FGuid& spawnerGuid)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (!facilityState.ResetBatchApplied || !WasResetSpawnerGuid(spawnerGuid)
        || !Replay::FacilityInspection::IsActorClass(actor, "MassEnemyAiSpawner"))
    {
        return;
    }

    auto* massSpawner = static_cast<SDK::AMassEnemyAiSpawner*>(actor);
    const SDK::FVector location = (*NativeApi::Functions().Mapped.ActorRootComponent.In(actor)) == nullptr
        ? SDK::FVector{} : (*NativeApi::Functions().Mapped.ActorRootComponent.In(actor))->K2_GetComponentLocation();
    LOG_INFO("Replay: Reset spawner native BeginPlay observed: identity = %s, guid = %08X-%08X-%08X-%08X, state = %d, active = %d, spawned = %d, location = (%.1f, %.1f, %.1f)",
        actor->GetFullName().c_str(), static_cast<unsigned int>(spawnerGuid.A),
        static_cast<unsigned int>(spawnerGuid.B), static_cast<unsigned int>(spawnerGuid.C),
        static_cast<unsigned int>(spawnerGuid.D), static_cast<int>(massSpawner->SpawnerState),
        massSpawner->ActiveEntitiesCount, massSpawner->SpawnedEntitiesCount,
        location.X, location.Y, location.Z);
}

/** Adds copied GUID words once without retaining the actor or a native container iterator. */
void FE1Progression::RecordObservedSpawnerGuid(const SDK::FGuid& spawnerGuid)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    const std::array<std::uint32_t, 4> words{
        static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
        static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
    if (std::find(facilityState.ObservedSpawnerGuids.begin(), facilityState.ObservedSpawnerGuids.end(), words)
        == facilityState.ObservedSpawnerGuids.end())
    {
        facilityState.ObservedSpawnerGuids.push_back(words);
    }
}

/** Checks whether this GUID has already been reported during the admitted world. */
bool FE1Progression::HasObservedSpawnerGuid(const SDK::FGuid& spawnerGuid)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    const std::array<std::uint32_t, 4> words{
        static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
        static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
    return std::find(facilityState.ObservedSpawnerGuids.begin(), facilityState.ObservedSpawnerGuids.end(), words)
        != facilityState.ObservedSpawnerGuids.end();
}

/** Checks copied native GUID words selected by the batch that actually completed. */
bool FE1Progression::WasResetSpawnerGuid(const SDK::FGuid& spawnerGuid)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    const std::array<std::uint32_t, 4> words{
        static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
        static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
    return std::find(facilityState.ResetSpawnerGuids.begin(), facilityState.ResetSpawnerGuids.end(), words)
        != facilityState.ResetSpawnerGuids.end();
}

/** Marks this save's current world for one completed-state admission check. */
void FE1Progression::MarkSaveLoadRearmPending()
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    const auto request = Replay::FacilityLifecycle::MarkSaveLoaded(
        Replay::FE1Facility::RuntimeState(), FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf()));
    if (request == Replay::SaveLoadAdmission::OrdinaryAttempted)
    {
        LOG_INFO("Replay: FE ordinary spawner proof was already attempted for this loaded world");
        return;
    }

    if (facilityState.SaveLoadRearmPending)
    {
        LOG_INFO("Replay: FE ordinary spawner proof request remains pending experience initialization");
    }
    else
    {
        LOG_WARN("Replay: FE ordinary spawner proof was not admitted because the current world is unavailable");
    }
}

/** Cancels pending or admitted state when its exact world ends. */
void FE1Progression::CancelSaveLoadRearm(SDK::UWorld* world)
{
    Replay::FacilityLifecycle::Cancel(Replay::FE1Facility::RuntimeState(), world);
}

/** Supplies existing FE1 selections and progression verification to the native batch operation. */
Replay::SpawnerRegeneration FE1Progression::OrdinarySpawnerOperations()
{
    return SpawnerRegeneration(FacilityLifecycle::RuntimeSelf(), ResetPlan().Spawners);
}


}
