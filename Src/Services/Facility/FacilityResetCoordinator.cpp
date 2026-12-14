/** Coordinates one synchronous native reset through the supplied facility plan. */
#include "FacilityResetCoordinator.h"
#include "Config/Config.h"
#include "Native/NativeApi.h"
#include "FacilityInspection.h"
#include "FacilityRuntimeState.h"
#include "FacilityVacancyLifecycle.h"
#include "FacilityOccupancy.h"
#include "Services/GameplayAuthorityService.h"
#include "FacilityVacancyLifecycle.h"
#include "plugin_helpers.h"

#include <type_traits>

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))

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
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
FacilityResetCoordinator::FacilityResetCoordinator(IPluginSelf* self, const FacilityResetPlan& plan,
    FacilityRuntimeState& state)
    : _self(self), _plan(plan), _state(state), _spawners(self, plan.Spawners)
{
}

/** Runs the admitted unloaded enemy and foundable reset for one authoritative world. */
bool FacilityResetCoordinator::ResetOrdinarySpawnerBatch(SDK::UWorld* world,
    bool& cancelFinalePreparation, bool vacancyAdmission)
{
    auto& facilityState = _state;
    if (!AdmitOrdinarySpawnerBatch(world, vacancyAdmission, cancelFinalePreparation))
    {
        return false;
    }

    bool disableCommonAliens = false;
#ifdef _DEBUG
    disableCommonAliens = ReplayConfig::ReadDisableCommonAliens(_self);
    LOG_INFO("Replay: Debug DisableCommonAliens at ordinary reset = %s",
        disableCommonAliens ? "on" : "off");
#endif

    bool disableDoorResets = false;
#ifdef _DEBUG
    disableDoorResets = ReplayConfig::ReadDisableDoorResets(_self);
#endif
    LOG_INFO("Replay: %s facility reset effective DisableDoorResets=%s", _plan.FacilityName,
        disableDoorResets ? "on" : "off");

    SDK::UMassEnemySpawnSubsystem* subsystem = nullptr;
    void* finishedSpawnerGuids = nullptr;
    std::size_t matchingBefore = 0;
    std::vector<std::array<std::uint32_t, 4>> selectedGuids;
    std::vector<std::array<std::uint32_t, 4>> preservedBefore;
    if (!_spawners.PrepareSpawnerBatch(world, &subsystem, &finishedSpawnerGuids,
        &matchingBefore, &selectedGuids, &preservedBefore, disableCommonAliens))
    {
        return false;
    }

    if (!_spawners.PreflightSpawnerBatch(world, matchingBefore, selectedGuids, true))
    {
        return false;
    }

    facilityState.ResetBatchApplied = ApplyAdmittedReset(world, subsystem, finishedSpawnerGuids,
        selectedGuids, preservedBefore, disableDoorResets, cancelFinalePreparation);
    return facilityState.ResetBatchApplied;
}

/** Enforces one attempt per authoritative world and the evidence-backed save admission. */
bool FacilityResetCoordinator::AdmitOrdinarySpawnerBatch(SDK::UWorld* world,
    bool vacancyAdmission, bool& cancelFinalePreparation)
{
    auto& facilityState = _state;
    if (!HasSharedResetAdmission(world))
    {
        cancelFinalePreparation = true;
        return false;
    }

    if (vacancyAdmission)
    {
        if (!PrepareVacancyAttempt(world))
        {
            return false;
        }
    }
    else if (facilityState.ResetBatchAttempted && facilityState.ResetBatchWorld == world)
    {
        return false;
    }

    const std::uint64_t attemptIdentity = FacilityVacancyLifecycle::BeginAttempt(facilityState, world);
    if (attemptIdentity == 0)
    {
        return false;
    }
    LOG_INFO("Replay: %s reset attempt identity=%llu admitted for preflight world=%p",
        _plan.FacilityName, static_cast<unsigned long long>(attemptIdentity),
        static_cast<void*>(world));
    facilityState.ResetBatchAttempted = true;
    facilityState.ResetBatchWorld = world;
    if (!IsNativeResetAdmissionReady(world))
    {
        return false;
    }

    facilityState.EligibleWorld = world;
    return true;
}

/** Confirms the common regeneration gate before operation-specific attempt checks. */
bool FacilityResetCoordinator::HasSharedResetAdmission(SDK::UWorld* world) const
{
    if (world == nullptr || _plan.HasSharedRegenerationAdmission == nullptr
        || !_plan.HasSharedRegenerationAdmission(world))
    {
        LOG_WARN("Replay: shared reset admission denied; authority, aggregate Outside occupancy, or authored-cell residency is unresolved");
        return false;
    }

    return true;
}

/** Validates current vacancy evidence and retires only a safely completed prior attempt. */
bool FacilityResetCoordinator::PrepareVacancyAttempt(SDK::UWorld* world)
{
    auto& facilityState = _state;
    if (!facilityState.RegenerationCooldownExpired || !facilityState.VacancyObservationActive
        || facilityState.VacancyWorld != world || !facilityState.VacancyOccupancyKnown
        || facilityState.VacancyOccupied || facilityState.VacancyFailureLatched)
    {
        LOG_WARN("Replay: vacancy reset preflight denied; current interval or known-empty evidence is unavailable");
        return false;
    }

    const bool priorOrdinaryAttempt = facilityState.ResetBatchAttempted
        && facilityState.ResetBatchWorld == world;
    const bool priorFinaleAttempt = facilityState.FinaleReplayAttempted
        && facilityState.FinaleReplayWorld == world;
    if (!priorOrdinaryAttempt && !priorFinaleAttempt)
    {
        return true;
    }

    const bool ordinaryBranchSafe = !priorOrdinaryAttempt
        || !facilityState.ResetBatchMutationStarted || facilityState.ResetBatchApplied;
    const bool finaleBranchRetired = !priorFinaleAttempt
        || (facilityState.FinaleReplayHandoffRetired
            && !facilityState.FinaleReplayPrepared
            && !facilityState.FinaleActorEvaluationQueued);
    if (!ordinaryBranchSafe || !facilityState.VacancyCycleComplete || !finaleBranchRetired)
    {
        LOG_WARN("Replay: vacancy reset preflight denied; earlier attempt is incomplete, uncertain, or still handing off");
        return false;
    }

    RetireCompletedVacancyAttempt();
    return true;
}

/** Clears the completed attempt's facility-local guards before a new vacancy attempt. */
void FacilityResetCoordinator::RetireCompletedVacancyAttempt()
{
    auto& facilityState = _state;
    facilityState.EligibleWorld = nullptr;
    facilityState.ObservedSpawnerGuids.clear();
    facilityState.ResetBatchAttempted = false;
    facilityState.ResetBatchApplied = false;
    facilityState.ResetBatchMutationStarted = false;
    facilityState.ResetBatchWorld = nullptr;
    facilityState.ResetSpawnerGuids.clear();
    facilityState.FinaleReplayAttempted = false;
    facilityState.FinaleReplayPrepared = false;
    facilityState.FinaleReplayHandoffRetired = false;
    facilityState.FinaleRecoveryPending = false;
    facilityState.FinaleRecoveryMutationStarted = false;
    facilityState.FinaleRecoveryAdmissionConsumed = false;
    facilityState.FinaleRecoveryPriorActivated = false;
    facilityState.IncompleteReplayRestorationFailed = false;
    facilityState.FinaleRecoveryPriorState = 0;
    facilityState.FinaleRecoveryPriorTime = 0.0f;
    facilityState.FinaleRecoveryWorldLoadIdentity = 0;
    facilityState.FinaleRecoveryAttemptIdentity = 0;
    facilityState.IncompleteReplayStreamingWatch = false;
    facilityState.IncompleteReplayCellResidencyKnown = false;
    facilityState.IncompleteReplayCellResident = false;
    facilityState.IncompleteReplayRestorationGeneration = 0;
    facilityState.IncompleteReplayRestoredGeneration = 0;
    facilityState.FinaleReplayWorld = nullptr;
    facilityState.FinaleReplayLevel = nullptr;
    facilityState.FinaleActorBeginPlayMask = 0;
    facilityState.FinaleChildTimelineMask = 0;
    facilityState.FinaleRadiationBefore = -1;
    facilityState.FinaleContinuationIdentity = 0;
}

/** Checks the game-thread, facility eligibility and native subsystem admission contract. */
bool FacilityResetCoordinator::IsNativeResetAdmissionReady(SDK::UWorld* world)
{
    if (_self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
        || _self->hooks->Engine->IsGameThread == nullptr || !_self->hooks->Engine->IsGameThread())
    {
        LOG_WARN("Replay: reset preflight denied; authoritative game-thread continuation unavailable");
        return false;
    }

    if (!_plan.IsResetEligible(world))
    {
        return false;
    }

    return true;
}

/** Applies the verified native mutation and retains its exact GUIDs for later observation. */
bool FacilityResetCoordinator::ApplyAdmittedReset(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
    bool disableDoorResets, bool& cancelFinalePreparation)
{
    auto& facilityState = _state;
    if (!HasSharedResetAdmission(world))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: reset transaction admission denied; shared regeneration gate changed");
        return false;
    }

    facilityState.ResetSpawnerGuids = selectedGuids;
    bool globalActive = false;
    const bool completionKnown = _plan.Spawners.ReadCompletion(
        static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world))), &globalActive);
    auto* gameState = static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    auto* mapMenuHelper = gameState != nullptr
        ? REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState,
            SDK::ACrMapMenuDataReplicationHelper*) : nullptr;
    const int32_t radiation = mapMenuHelper != nullptr
        ? REPLAY_MAPPED_VALUE(RadiationLevel, mapMenuHelper,
            decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated)) : -1;
    if (!completionKnown || !globalActive || radiation < 0)
    {
        LOG_WARN("Replay: reset preflight denied; global Active or radiation before-state is unknown");
        return false;
    }

    return PrepareAndApplyRegenerationBatches(world, subsystem, finishedSpawnerGuids,
        selectedGuids, preservedGuids, globalActive, radiation, disableDoorResets,
        cancelFinalePreparation);
}

/** Stages facility-local devices, doors, infections, and foundables before commit. */
bool FacilityResetCoordinator::PrepareAndApplyRegenerationBatches(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
    bool globalActive, int32_t radiation, bool disableDoorResets,
    bool& cancelFinalePreparation)
{
    void* entityManager = nullptr;
    _spawners.ReadWorldMassEntityManager(world, &entityManager);
    Replay::TimelineDeviceRegeneration timelineDevice(_self, _plan.TimelineDeviceGuid);
    Replay::DoorRegeneration doors(_self, _plan.Doors);
    Replay::InfectionRegeneration infections(_plan.Cysts,
        _plan.Controllers, _plan.InfectionCells);
    Replay::FoundableRegeneration foundables(_self, _plan.Foundables);
    Replay::MassSpawnerRearm massSpawner(_self, _plan.MassSpawner);
    if (!massSpawner.Prepare(world))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: %s reset denied before live mutation; %s spawner admission failed", _plan.FacilityName, _plan.MassSpawnerName);
        return false;
    }

    if (!PrepareRegenerationBatches(world, entityManager, selectedGuids.size(),
        timelineDevice, doors, infections, foundables, disableDoorResets,
        cancelFinalePreparation))
    {
        return false;
    }

    bool timelineRecordRemoved = false;
    if (!CommitTimelineAndOrdinaryReset(world, subsystem, finishedSpawnerGuids,
        selectedGuids, preservedGuids, globalActive, radiation, timelineDevice,
        doors, infections, disableDoorResets, &timelineRecordRemoved,
        cancelFinalePreparation))
    {
        return false;
    }

    if (!CommitInfectionAndFoundableBatches(infections, foundables,
        timelineRecordRemoved, selectedGuids.size(), cancelFinalePreparation))
    {
        return false;
    }

    if (!massSpawner.Commit(world))
    {
        cancelFinalePreparation = true;
        LOG_ERROR("Replay: %s reset failed during %s spawner rearm; finale preparation cancelled", _plan.FacilityName, _plan.MassSpawnerName);
        return false;
    }

    return true;
}

/** Commits prepared infection state before its linked foundable inventories. */
bool FacilityResetCoordinator::CommitInfectionAndFoundableBatches(
    Replay::InfectionRegeneration& infections,
    Replay::FoundableRegeneration& foundables,
    bool timelineRecordRemoved, std::size_t selectedEnemyTargets,
    bool& cancelFinalePreparation)
{
    const Replay::InfectionRegeneration::CommitResult infectionResult = infections.Commit();
    if (!infectionResult.Succeeded)
    {
        cancelFinalePreparation = true;
        LOG_ERROR("Replay: infection commit failed; facility reset=failed; generator-record-removed=%s ordinary-targets=%llu cyst-records-restored=%llu area-volume-records-restored=%llu infection-native-writes=%llu foundable-commit=no finale-preparation=cancelled",
            timelineRecordRemoved ? "yes" : "no",
            static_cast<unsigned long long>(selectedEnemyTargets),
            static_cast<unsigned long long>(infectionResult.RestoredRecords),
            static_cast<unsigned long long>(infectionResult.RestoredAreaVolumeRecords),
            static_cast<unsigned long long>(infectionResult.NativeWrites));
        return false;
    }

    foundables.Commit();
    return true;
}

/** Commits the staged timeline device record and ordinary reset after final validation. */
bool FacilityResetCoordinator::CommitTimelineAndOrdinaryReset(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
    bool globalActive, int32_t radiation,
    Replay::TimelineDeviceRegeneration& timelineDevice,
    Replay::DoorRegeneration& doors,
    Replay::InfectionRegeneration& infections, bool disableDoorResets,
    bool* timelineRecordRemoved,
    bool& cancelFinalePreparation)
{
    if (!ValidateTimelineResetCommitContext(world, subsystem, finishedSpawnerGuids,
        cancelFinalePreparation))
    {
        return false;
    }

    if (!CommitDoorAndTimelineDeviceReset(world, timelineDevice, doors, infections,
        disableDoorResets, timelineRecordRemoved, cancelFinalePreparation))
    {
        return false;
    }

    if (_spawners.ApplyFinishedSpawnerReset(world, subsystem, finishedSpawnerGuids,
        selectedGuids, preservedGuids, globalActive, radiation))
    {
        return true;
    }

    ReportOrdinaryResetFailure(*timelineRecordRemoved, cancelFinalePreparation);
    return false;
}

/** Cancels finale preparation and reports an ordinary reset failure after device commit. */
void FacilityResetCoordinator::ReportOrdinaryResetFailure(bool timelineRecordRemoved,
    bool& cancelFinalePreparation)
{
    cancelFinalePreparation = true;
    LOG_ERROR("Replay: ordinary reset failed after door/%s record reset; generator-record-removed=%s foundable=not-committed infection=not-committed finale-preparation=cancelled", _plan.TimelineDeviceShortName,
        timelineRecordRemoved ? "yes" : "no");
}

/** Validates the live world and native subsystem required by the commit stage. */
bool FacilityResetCoordinator::ValidateTimelineResetCommitContext(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    bool& cancelFinalePreparation)
{
    if (world != nullptr && HasSharedResetAdmission(world)
        && world == FacilityInspection::CurrentWorld(_self) && subsystem != nullptr
        && finishedSpawnerGuids != nullptr)
    {
        return true;
    }

    cancelFinalePreparation = true;
    LOG_WARN("Replay: %s reset denied before %s commit; ordinary native reset preflight is unavailable", _plan.FacilityName, _plan.TimelineDeviceShortName);
    return false;
}

/** Commits verified door and timeline records after validating the staged reset state. */
bool FacilityResetCoordinator::CommitDoorAndTimelineDeviceReset(SDK::UWorld* world,
    Replay::TimelineDeviceRegeneration& timelineDevice,
    Replay::DoorRegeneration& doors,
    Replay::InfectionRegeneration& infections, bool disableDoorResets,
    bool* timelineRecordRemoved,
    bool& cancelFinalePreparation)
{
    if (timelineRecordRemoved == nullptr
        || !ValidatePreparedRegenerationBatches(world, timelineDevice, doors,
            infections, disableDoorResets))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: %s reset denied before live mutation; %s, infection, or world state changed after preparation", _plan.FacilityName, _plan.TimelineDeviceShortName);
        return false;
    }

    _state.ResetBatchMutationStarted = true;
    if (!disableDoorResets && !CommitDoorRegenerationBatch(doors, cancelFinalePreparation))
    {
        return false;
    }

    const Replay::TimelineDeviceRegeneration::CommitResult timelineResult = timelineDevice.Commit();
    *timelineRecordRemoved = timelineResult.RecordRemoved;
    LogTimelineDeviceCommitResult(timelineResult);
    if (!timelineResult.Succeeded)
    {
        cancelFinalePreparation = true;
        LOG_ERROR("Replay: %s commit failed after door batch; door-reset=%s ordinary, infection, foundable, and finale commits stopped; removal-attempted=%s removed-verified=%s post-state-verified=%s entries-before/after=%llu/%llu", _plan.TimelineDeviceShortName,
            disableDoorResets ? "skipped" : "committed",
            timelineResult.RemovalAttempted ? "yes" : "no",
            timelineResult.RecordRemoved ? "yes" : "no",
            timelineResult.PostStateVerified ? "yes" : "no",
            static_cast<unsigned long long>(timelineResult.EntriesBefore),
            static_cast<unsigned long long>(timelineResult.EntriesAfter));
        return false;
    }

    return true;
}

/** Revalidates every staged map and the authoritative world before mutation. */
bool FacilityResetCoordinator::ValidatePreparedRegenerationBatches(SDK::UWorld* world,
    Replay::TimelineDeviceRegeneration& timelineDevice,
    Replay::DoorRegeneration& doors,
    Replay::InfectionRegeneration& infections, bool disableDoorResets)
{
    return world == FacilityInspection::CurrentWorld(_self) && timelineDevice.ValidatePreparedState()
        && (disableDoorResets || doors.ValidatePreparedState())
        && infections.ValidatePreparedState();
}

/** Removes verified door records and confirms all unrelated saved entries remain intact. */
bool FacilityResetCoordinator::CommitDoorRegenerationBatch(
    Replay::DoorRegeneration& doors, bool& cancelFinalePreparation)
{
    const Replay::DoorRegeneration::CommitResult result = doors.Commit();
    LOG_INFO("Replay: %s door reset=%s targets-present=%llu records-removed=%llu infection-controller-door-records-reset=%llu records-preserved=%llu entries-before/after=%llu/%llu", _plan.FacilityName,
        result.Succeeded ? "verified" : "failed",
        static_cast<unsigned long long>(result.TargetsPresent),
        static_cast<unsigned long long>(result.RecordsRemoved),
        static_cast<unsigned long long>(result.RecordsUpdated),
        static_cast<unsigned long long>(result.RecordsPreserved),
        static_cast<unsigned long long>(result.EntriesBefore),
        static_cast<unsigned long long>(result.EntriesAfter));
    if (result.Succeeded)
    {
        return true;
    }

    cancelFinalePreparation = true;
    LOG_ERROR("Replay: %s reset denied before %s commit; door batch failed verification", _plan.FacilityName, _plan.TimelineDeviceShortName);
    return false;
}

/** Emits one bounded summary of the timeline device record mutation result. */
void FacilityResetCoordinator::LogTimelineDeviceCommitResult(
    const Replay::TimelineDeviceRegeneration::CommitResult& result)
{
    LOG_INFO("Replay: %s record reset=%s removed=%s removal-attempted=%s post-state-verified=%s entries-before/after=%llu/%llu unrelated-preserved=%llu", _plan.TimelineDeviceName,
        result.Succeeded ? "verified" : "failed",
        result.RecordRemoved ? "yes"
            : result.TargetWasPresent ? "not-verified" : "no-op-already-absent",
        result.RemovalAttempted ? "yes" : "no",
        result.PostStateVerified ? "yes" : "no",
        static_cast<unsigned long long>(result.EntriesBefore),
        static_cast<unsigned long long>(result.EntriesAfter),
        static_cast<unsigned long long>(result.UnrelatedEntriesPreserved));
}

/** Prepares the timeline device record, infection, and foundable batches without mutating them. */
bool FacilityResetCoordinator::PrepareRegenerationBatches(SDK::UWorld* world,
    void* entityManager, std::size_t selectedEnemyTargets,
    Replay::TimelineDeviceRegeneration& timelineDevice,
    Replay::DoorRegeneration& doors,
    Replay::InfectionRegeneration& infections,
    Replay::FoundableRegeneration& foundables, bool disableDoorResets,
    bool& cancelFinalePreparation)
{
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    if (!_plan.ConfirmNoResidentTimelineDevice(_self, world))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: %s reset denied before live mutation; %s residency is present or could not be verified", _plan.FacilityName, _plan.TimelineDeviceName);
        return false;
    }

    if (!disableDoorResets && !_plan.ConfirmNoResidentDoors(world))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: %s reset denied before live mutation; a native %s door is resident or door-cell residency could not be verified", _plan.FacilityName, _plan.FacilityName);
        return false;
    }

    if (!PrepareTimelineAndDoorBatches(gameState, timelineDevice, doors,
        disableDoorResets, cancelFinalePreparation))
    {
        return false;
    }

    return PrepareEncounterRegenerationBatches(world, entityManager,
        selectedEnemyTargets, infections, foundables, disableDoorResets,
        cancelFinalePreparation);
}

/** Prepares the generator and optional door records without changing persistent state. */
bool FacilityResetCoordinator::PrepareTimelineAndDoorBatches(
    SDK::ACrGameStateBase* gameState,
    Replay::TimelineDeviceRegeneration& timelineDevice,
    Replay::DoorRegeneration& doors, bool disableDoorResets,
    bool& cancelFinalePreparation)
{
    LOG_INFO("Replay: facility reset %s record preparation starting", _plan.TimelineDeviceName);
    if (!timelineDevice.Prepare(gameState))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: %s reset denied before live mutation; %s record preparation failed", _plan.FacilityName, _plan.TimelineDeviceName);
        return false;
    }

    if (disableDoorResets)
    {
        LOG_INFO("Replay: %s door regeneration skipped by Debug.DisableDoorResets; other reset stages continue", _plan.FacilityName);
    }
    else if (!doors.Prepare(gameState))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: %s reset denied before live mutation; complete door batch preparation failed", _plan.FacilityName);
        return false;
    }

    return true;
}

/** Stages cysts, optional door-controller records, and foundable inventories before mutation. */
bool FacilityResetCoordinator::PrepareEncounterRegenerationBatches(SDK::UWorld* world,
    void* entityManager, std::size_t selectedEnemyTargets,
    Replay::InfectionRegeneration& infections,
    Replay::FoundableRegeneration& foundables,
    bool disableDoorResets, bool& cancelFinalePreparation)
{
    LOG_INFO("Replay: facility reset infection regeneration preparation starting; selected ordinary enemy targets=%llu",
        static_cast<unsigned long long>(selectedEnemyTargets));
    if (!infections.Prepare(world, !disableDoorResets))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: %s reset denied before live mutation; complete infection preparation failed", _plan.FacilityName);
        return false;
    }

    LOG_INFO("Replay: facility reset foundable regeneration preparation starting; selected ordinary enemy targets=%llu",
        static_cast<unsigned long long>(selectedEnemyTargets));
    if (!foundables.Prepare(world, entityManager))
    {
        std::array<std::uint32_t, 4> spawnerGuid{};
        std::uint32_t persistentId = 0;
        bool usesInputContainer = false;
        if (foundables.GetResidentDeferral(&spawnerGuid, &persistentId, &usesInputContainer))
        {
            _state.FoundableRepresentationRetryPending = true;
            _state.FoundableRepresentationSpawnerGuid = spawnerGuid;
            _state.FoundableRepresentationPersistentId = persistentId;
            _state.FoundableRepresentationUsesInputContainer = usesInputContainer;
            _state.ResetBatchAttempted = false;
            _state.ResetBatchApplied = false;
            _state.ResetBatchMutationStarted = false;
            _state.ResetBatchWorld = nullptr;
            _state.EligibleWorld = nullptr;
            _state.ResetSpawnerGuids.clear();
            LOG_INFO("Replay: foundable preflight deferred for retiring Mass representation placement=%08X-%08X-%08X-%08X persistent-id=%u; no live reset mutation occurred",
                spawnerGuid[0], spawnerGuid[1], spawnerGuid[2], spawnerGuid[3], persistentId);
        }
        cancelFinalePreparation = true;
        LOG_WARN("Replay: %s reset denied before live mutation; complete foundable preparation failed", _plan.FacilityName);
        return false;
    }

    return true;
}
}
