/** Coordinates one synchronous native reset through the supplied facility plan. */
#include "FacilityResetCoordinator.h"
#include "Config/Config.h"
#include "Native/NativeApi.h"
#include "FacilityInspection.h"
#include "FacilityRuntimeState.h"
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
namespace
{
const char* ResetMutationStageName(ResetMutationStage stage)
{
    switch (stage)
    {
    case ResetMutationStage::OrdinarySpawners: return "ordinary spawners";
    case ResetMutationStage::Doors: return "doors";
    case ResetMutationStage::BackupGenerator: return "backup generator";
    case ResetMutationStage::Infections: return "infections";
    case ResetMutationStage::Foundables: return "foundables";
    case ResetMutationStage::OrdinaryMassSpawner: return "ordinary Mass spawner";
    case ResetMutationStage::FinaleMassSpawners: return "finale Mass spawners";
    case ResetMutationStage::ControlStation: return "Control Station";
    case ResetMutationStage::GlobalProgression: return "global progression";
    case ResetMutationStage::Complete: return "complete";
    default: return "none";
    }
}
}

FacilityResetCoordinator::FacilityResetCoordinator(IPluginSelf* self, const FacilityResetPlan& plan,
    FacilityRuntimeState& state)
    : _self(self), _plan(plan), _state(state), _spawners(self, plan.Spawners)
{
}

/** Runs the admitted unloaded enemy and foundable reset for one authoritative world. */
bool FacilityResetCoordinator::ResetRegeneration(SDK::UWorld* world, bool vacancyAdmission)
{
    auto& facilityState = _state;
    if (!AdmitOrdinarySpawnerBatch(world, vacancyAdmission))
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
    LOG_INFO("Replay: %s facility reset effective DisableDoorResets = %s", _plan.FacilityName,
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
        selectedGuids, preservedBefore, disableDoorResets);
    if (!facilityState.ResetBatchApplied && facilityState.ResetBatchMutationStarted)
    {
        facilityState.VacancyFailureLatched = true;
        LOG_ERROR("Replay: %s regeneration partially mutated native state, last verified stage = %s, automatic retries latched for this world load",
            _plan.FacilityName,
            ResetMutationStageName(facilityState.ResetLastCompletedStage));
    }
    return facilityState.ResetBatchApplied;
}

/** Enforces one attempt per authoritative world and the evidence-backed save admission. */
bool FacilityResetCoordinator::AdmitOrdinarySpawnerBatch(SDK::UWorld* world,
    bool vacancyAdmission)
{
    auto& facilityState = _state;
    if (!HasSharedResetAdmission(world))
    {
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
    LOG_INFO("Replay: %s native regeneration attempt identity = %llu admitted for preflight, world = %p",
        _plan.FacilityName, static_cast<unsigned long long>(attemptIdentity),
        static_cast<void*>(world));
    facilityState.ResetBatchAttempted = true;
    facilityState.ResetBatchWorld = world;
    facilityState.ResetLastCompletedStage = ResetMutationStage::None;
    facilityState.ResetBatchApplied = false;
    facilityState.RegenerationRadiationBefore = -1;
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
        LOG_WARN("Replay: shared reset admission denied, authority, aggregate Outside occupancy, or authored cell residency is unresolved");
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
        LOG_WARN("Replay: vacancy reset preflight denied, current interval or known empty evidence is unavailable");
        return false;
    }

    const bool priorAttempt = facilityState.ResetBatchAttempted
        && facilityState.ResetBatchWorld == world;
    if (!priorAttempt)
    {
        return true;
    }

    const bool priorOperationSafe = !priorAttempt
        || !facilityState.ResetBatchMutationStarted || facilityState.ResetBatchApplied;
    if (!priorOperationSafe || !facilityState.VacancyCycleComplete)
    {
        LOG_WARN("Replay: vacancy reset preflight denied, earlier attempt is incomplete, uncertain, or still handing off");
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
    facilityState.RegenerationRadiationBefore = -1;
    facilityState.ResetLastCompletedStage = ResetMutationStage::None;
}

/** Checks the game thread, current completed native state and finale admission contract. */
bool FacilityResetCoordinator::IsNativeResetAdmissionReady(SDK::UWorld* world)
{
    if (_self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
        || _self->hooks->Engine->IsGameThread == nullptr || !_self->hooks->Engine->IsGameThread())
    {
        LOG_WARN("Replay: reset preflight denied, authoritative game thread continuation unavailable");
        return false;
    }

    if (_plan.HasCompletedNativeState == nullptr
        || !_plan.HasCompletedNativeState(world))
    {
        LOG_WARN("Replay: reset preflight denied because current native completion evidence is incomplete");
        return false;
    }

    return _plan.PreflightFinaleMassRetirement != nullptr
        && _plan.PreflightFinaleMassRetirement(world);
}

/** Applies the verified native mutation and retains its exact GUIDs for later observation. */
bool FacilityResetCoordinator::ApplyAdmittedReset(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
    bool disableDoorResets)
{
    auto& facilityState = _state;
    if (!HasSharedResetAdmission(world))
    {
        LOG_WARN("Replay: reset transaction admission denied, shared regeneration gate changed");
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
    SDK::ECrMegamachineState nativeState = SDK::ECrMegamachineState::Undefined;
    const bool nativeStateKnown = NativeApi::ReadForgottenEngineState(world,
        &nativeState);
    if (!completionKnown || !globalActive || !nativeStateKnown
        || nativeState != SDK::ECrMegamachineState::Active || radiation < 0)
    {
        LOG_WARN("Replay: reset preflight denied, native Active progression, replication helper, or radiation before state is unavailable or inconsistent");
        return false;
    }

    facilityState.RegenerationRadiationBefore = radiation;
#ifdef _DEBUG
    LOG_INFO("Replay: native regeneration preflight accepted, nativeState = Active, replicationState = Active, radiation = %d, stationAndGeneratorSnapshots = verified",
        radiation);
#endif

    return PrepareAndApplyRegenerationBatches(world, subsystem, finishedSpawnerGuids,
        selectedGuids, preservedGuids, globalActive, radiation, disableDoorResets);
}

/** Stages facility-local devices, doors, infections, and foundables before commit. */
bool FacilityResetCoordinator::PrepareAndApplyRegenerationBatches(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
    bool globalActive, int32_t radiation, bool disableDoorResets)
{
    void* entityManager = nullptr;
    _spawners.ReadWorldMassEntityManager(world, &entityManager);
    Replay::TimelineDeviceRegeneration timelineDevice(_self, _plan.TimelineDeviceGuid);
    Replay::TimelineDeviceRegeneration stationDevice(_self, _plan.ControlStationGuid);
    Replay::DoorRegeneration doors(_self, _plan.Doors);
    Replay::InfectionRegeneration infections(_plan.Cysts,
        _plan.Controllers, _plan.InfectionCells);
    Replay::FoundableRegeneration foundables(_self, _plan.Foundables);
    Replay::MassSpawnerRearm massSpawner(_self, _plan.MassSpawner);
    if (!massSpawner.Prepare(world))
    {
        LOG_WARN("Replay: %s reset denied before live mutation, %s spawner admission failed", _plan.FacilityName, _plan.MassSpawnerName);
        return false;
    }

    auto* gameState = static_cast<SDK::ACrGameStateBase*>(
        (*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    if (!stationDevice.Prepare(gameState))
    {
        LOG_WARN("Replay: %s reset denied before mutation, exact Control Station record snapshot failed",
            _plan.FacilityName);
        return false;
    }

    if (!PrepareRegenerationBatches(world, entityManager, selectedGuids.size(),
        timelineDevice, doors, infections, foundables, disableDoorResets))
    {
        return false;
    }

    if (!stationDevice.ValidatePreparedState())
    {
        LOG_WARN("Replay: %s reset denied before mutation, Control Station record changed after preflight",
            _plan.FacilityName);
        return false;
    }

    bool timelineRecordRemoved = false;
    if (!CommitTimelineAndOrdinaryReset(world, subsystem, finishedSpawnerGuids,
        selectedGuids, preservedGuids, globalActive, radiation, timelineDevice,
        doors, infections, disableDoorResets, &timelineRecordRemoved))
    {
        return false;
    }

    if (!CommitInfectionAndFoundableBatches(infections, foundables, world,
        timelineRecordRemoved, selectedGuids.size()))
    {
        return false;
    }

    if (!massSpawner.Commit(world))
    {
        LOG_ERROR("Replay: %s regeneration failed during %s spawner rearm after possible native mutation", _plan.FacilityName, _plan.MassSpawnerName);
        return false;
    }

    _state.ResetLastCompletedStage = ResetMutationStage::OrdinaryMassSpawner;
    if (_plan.RetireFinaleMassSpawners == nullptr
        || !_plan.RetireFinaleMassSpawners(world))
    {
        LOG_ERROR("Replay: %s regeneration failed retiring finale Mass work after possible native mutation",
            _plan.FacilityName);
        return false;
    }
    _state.ResetLastCompletedStage = ResetMutationStage::FinaleMassSpawners;

    if (!CommitStationAndProgressionTransition(world, timelineDevice,
        stationDevice, foundables))
    {
        return false;
    }

    _state.ResetLastCompletedStage = ResetMutationStage::Complete;
    _state.ResetBatchApplied = true;
    LOG_INFO("Replay: %s complete native regeneration verified, Control Station and backup generator records absent, Forgotten Engine Inactive, radiation preserved, unrelated records preserved",
        _plan.FacilityName);

    return true;
}

/** Removes the station record, applies Inactive last, and verifies the whole operation. */
bool FacilityResetCoordinator::CommitStationAndProgressionTransition(
    SDK::UWorld* world, Replay::TimelineDeviceRegeneration& generator,
    Replay::TimelineDeviceRegeneration& station,
    Replay::FoundableRegeneration& foundables)
{
    auto* gameState = world == nullptr ? nullptr
        : static_cast<SDK::ACrGameStateBase*>(
            (*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    if (!ValidateFinalTransitionContext(world, gameState)
        || !CommitAndVerifyStationRemoval(gameState, generator, station))
    {
        return false;
    }
    if (!ValidateFinalTransitionContext(world, gameState)
        || !station.VerifyTargetAbsent() || !generator.VerifyTargetAbsent())
    {
        LOG_ERROR("Replay: final native progression transition denied, authority, ownership, or radiation changed after station removal");
        return false;
    }
    if (!NativeApi::SetForgottenEngineState(world,
        SDK::ECrMegamachineState::Inactive))
    {
        LOG_ERROR("Replay: native SetMegamachineState(Inactive) failed after Control Station removal");
        return false;
    }

#ifdef _DEBUG
    LOG_INFO("Replay: native SetMegamachineState(Inactive) completed, verifying replication helper and preserved radiation");
#endif
    _state.ResetLastCompletedStage = ResetMutationStage::GlobalProgression;
    if (!VerifyFinalNativeState(world, gameState, generator, station))
    {
        return false;
    }
    if (!foundables.VerifyCommitted(world, "after native Inactive transition"))
    {
        LOG_ERROR("Replay: final foundable inventory verification failed after native progression transition, regeneration success and notification suppressed");
        return false;
    }
    return true;
}

/** Commits the station removal and proves both timeline records are absent. */
bool FacilityResetCoordinator::CommitAndVerifyStationRemoval(
    SDK::ACrGameStateBase* gameState,
    Replay::TimelineDeviceRegeneration& generator,
    Replay::TimelineDeviceRegeneration& station)
{
    if (!station.RefreshAfterMapMutation(gameState, _plan.TimelineDeviceGuid))
    {
        LOG_ERROR("Replay: final regeneration stage rejected, station snapshot, authority, ownership, or radiation changed");
        return false;
    }
    _state.ResetLastCompletedStage = ResetMutationStage::FinaleMassSpawners;
    const auto result = station.Commit();
    LogTimelineDeviceCommitResult(result);
#ifdef _DEBUG
    LOG_INFO("Replay: Control Station native map removal attempted = %s, verified = %s",
        result.RemovalAttempted ? "yes" : "no",
        result.Succeeded && result.RecordRemoved ? "yes" : "no");
#endif
    if (result.Succeeded && result.RecordRemoved
        && station.VerifyTargetAbsent() && generator.VerifyTargetAbsent())
    {
        _state.ResetLastCompletedStage = ResetMutationStage::ControlStation;
        return true;
    }
    LOG_ERROR("Replay: final regeneration station removal failed or backup generator absence did not verify, global progression was not changed");
    return false;
}

/** Revalidates authority, native ownership, Active progression, and original radiation. */
bool FacilityResetCoordinator::ValidateFinalTransitionContext(SDK::UWorld* world,
    SDK::ACrGameStateBase* gameState) const
{
    SDK::ECrMegamachineState nativeState = SDK::ECrMegamachineState::Undefined;
    if (world == nullptr || gameState == nullptr
        || world != FacilityInspection::CurrentWorld(_self)
        || !GameplayAuthorityService::AllowsGameplayMutation(world)
        || (*NativeApi::Functions().Mapped.ActorRole.In(gameState))
            != SDK::ENetRole::ROLE_Authority
        || !NativeApi::ReadForgottenEngineState(world, &nativeState)
        || nativeState != SDK::ECrMegamachineState::Active)
    {
        return false;
    }

    auto* helper = REPLAY_MAPPED_VALUE(GameStateForgottenEngineHelper, gameState,
        SDK::ACrForgottenEngineReplicationHelper*);
    auto* radiationHelper = REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper,
        gameState, SDK::ACrMapMenuDataReplicationHelper*);
    return helper != nullptr && radiationHelper != nullptr
        && REPLAY_MAPPED_VALUE(ForgottenEngineState, helper,
            decltype(SDK::ACrForgottenEngineReplicationHelper::ForgottenEngineState))
            == SDK::ECrMegamachineState::Active
        && REPLAY_MAPPED_VALUE(RadiationLevel, radiationHelper,
            decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated))
            == _state.RegenerationRadiationBefore;
}

/** Verifies the final native progression, helper, radiation, and both removed records. */
bool FacilityResetCoordinator::VerifyFinalNativeState(SDK::UWorld* world,
    SDK::ACrGameStateBase* gameState,
    Replay::TimelineDeviceRegeneration& generator,
    Replay::TimelineDeviceRegeneration& station)
{
    SDK::ECrMegamachineState nativeState = SDK::ECrMegamachineState::Undefined;
    auto* helper = gameState != nullptr
        ? REPLAY_MAPPED_VALUE(GameStateForgottenEngineHelper, gameState,
            SDK::ACrForgottenEngineReplicationHelper*) : nullptr;
    auto* radiationHelper = gameState != nullptr
        ? REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState,
            SDK::ACrMapMenuDataReplicationHelper*) : nullptr;
    const bool verified = NativeApi::ReadForgottenEngineState(world, &nativeState)
        && nativeState == SDK::ECrMegamachineState::Inactive
        && helper != nullptr
        && REPLAY_MAPPED_VALUE(ForgottenEngineState, helper,
            decltype(SDK::ACrForgottenEngineReplicationHelper::ForgottenEngineState))
            == SDK::ECrMegamachineState::Inactive
        && radiationHelper != nullptr
        && REPLAY_MAPPED_VALUE(RadiationLevel, radiationHelper,
            decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated))
            == _state.RegenerationRadiationBefore
        && generator.VerifyTargetAbsent() && station.VerifyTargetAbsent()
        && station.VerifyUnrelatedEntries();
    if (!verified)
    {
        LOG_ERROR("Replay: complete regeneration verification failed after native progression write, success and notification suppressed");
        return false;
    }

    LOG_INFO("Replay: native Forgotten Engine transition verified Inactive, replication helper agrees and radiation = %d was preserved",
        _state.RegenerationRadiationBefore);
    return true;
}

/** Commits prepared infection state before its linked foundable inventories. */
bool FacilityResetCoordinator::CommitInfectionAndFoundableBatches(
    Replay::InfectionRegeneration& infections,
    Replay::FoundableRegeneration& foundables,
    SDK::UWorld* world, bool timelineRecordRemoved,
    std::size_t selectedEnemyTargets)
{
    const Replay::InfectionRegeneration::CommitResult infectionResult = infections.Commit();
    if (!infectionResult.Succeeded)
    {
        LOG_ERROR("Replay: infection commit failed, native regeneration = failed, backupGeneratorRecordRemoved = %s, ordinaryTargets = %llu, cystRecordsRestored = %llu, areaVolumeRecordsRestored = %llu, infectionNativeWrites = %llu, foundableAndLaterStages = not committed",
            timelineRecordRemoved ? "yes" : "no",
            static_cast<unsigned long long>(selectedEnemyTargets),
            static_cast<unsigned long long>(infectionResult.RestoredRecords),
            static_cast<unsigned long long>(infectionResult.RestoredAreaVolumeRecords),
            static_cast<unsigned long long>(infectionResult.NativeWrites));
        return false;
    }

    _state.ResetLastCompletedStage = ResetMutationStage::Infections;
    if (!foundables.Commit(world))
    {
        LOG_ERROR("Replay: foundable commit or authoritative verification failed after native mutation, regeneration success and notification suppressed");
        return false;
    }
    _state.ResetLastCompletedStage = ResetMutationStage::Foundables;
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
    bool* timelineRecordRemoved)
{
    if (!ValidateTimelineResetCommitContext(world, subsystem, finishedSpawnerGuids))
    {
        return false;
    }

    if (!ValidatePreparedRegenerationBatches(world, timelineDevice, doors,
        infections, disableDoorResets))
    {
        LOG_WARN("Replay: %s reset denied before native mutation, staged local snapshots changed",
            _plan.FacilityName);
        return false;
    }

    _state.ResetBatchMutationStarted = true;
#ifdef _DEBUG
    LOG_INFO("Replay: native regeneration mutation starting, first possible write is ordinary spawner reset");
#endif
    if (!_spawners.ApplyFinishedSpawnerReset(world, subsystem,
        finishedSpawnerGuids, selectedGuids, preservedGuids, globalActive,
        radiation))
    {
        ReportOrdinaryResetFailure();
        return false;
    }
    _state.ResetLastCompletedStage = ResetMutationStage::OrdinarySpawners;

    if (!CommitDoorAndTimelineDeviceReset(world, timelineDevice, doors, infections,
        disableDoorResets, timelineRecordRemoved))
    {
        return false;
    }
    _state.ResetLastCompletedStage = ResetMutationStage::BackupGenerator;
    return true;
}

/** Reports failure after the ordinary spawner operation. */
void FacilityResetCoordinator::ReportOrdinaryResetFailure()
{
    LOG_ERROR("Replay: native regeneration failed during ordinary spawner reset, backup generator and later stages were not committed");
}

/** Validates the live world and native subsystem required by the commit stage. */
bool FacilityResetCoordinator::ValidateTimelineResetCommitContext(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids)
{
    if (world != nullptr && HasSharedResetAdmission(world)
        && world == FacilityInspection::CurrentWorld(_self) && subsystem != nullptr
        && finishedSpawnerGuids != nullptr)
    {
        return true;
    }
    LOG_WARN("Replay: %s reset denied before %s commit, ordinary native reset preflight is unavailable", _plan.FacilityName, _plan.TimelineDeviceShortName);
    return false;
}

/** Commits verified door and timeline records after validating the staged reset state. */
bool FacilityResetCoordinator::CommitDoorAndTimelineDeviceReset(SDK::UWorld* world,
    Replay::TimelineDeviceRegeneration& timelineDevice,
    Replay::DoorRegeneration& doors,
    Replay::InfectionRegeneration& infections, bool disableDoorResets,
    bool* timelineRecordRemoved)
{
    if (timelineRecordRemoved == nullptr
        || !ValidatePreparedRegenerationBatches(world, timelineDevice, doors,
            infections, disableDoorResets))
    {
        LOG_WARN("Replay: %s reset denied before live mutation, %s, infection, or world state changed after preparation", _plan.FacilityName, _plan.TimelineDeviceShortName);
        return false;
    }

    _state.ResetBatchMutationStarted = true;
    if (!disableDoorResets && !CommitDoorRegenerationBatch(doors))
    {
        return false;
    }

    const Replay::TimelineDeviceRegeneration::CommitResult timelineResult = timelineDevice.Commit();
    *timelineRecordRemoved = timelineResult.RecordRemoved;
    LogTimelineDeviceCommitResult(timelineResult);
    if (!timelineResult.Succeeded)
    {
        LOG_ERROR("Replay: %s commit failed after door batch, doorReset = %s ordinary, infection, foundable, and finale commits stopped, removalAttempted = %s, removedVerified = %s, postStateVerified = %s, entriesBeforeAfter = %llu/%llu", _plan.TimelineDeviceShortName,
            disableDoorResets ? "skipped" : "committed",
            timelineResult.RemovalAttempted ? "yes" : "no",
            timelineResult.RecordRemoved ? "yes" : "no",
            timelineResult.PostStateVerified ? "yes" : "no",
            static_cast<unsigned long long>(timelineResult.EntriesBefore),
            static_cast<unsigned long long>(timelineResult.EntriesAfter));
        return false;
    }

    if (!disableDoorResets)
    {
        _state.ResetLastCompletedStage = ResetMutationStage::Doors;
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
    Replay::DoorRegeneration& doors)
{
    const Replay::DoorRegeneration::CommitResult result = doors.Commit();
    LOG_INFO("Replay: %s door reset = %s, targetsPresent = %llu, recordsRemoved = %llu, infectionControllerDoorRecordsReset = %llu, recordsPreserved = %llu, entriesBeforeAfter = %llu/%llu", _plan.FacilityName,
        result.Succeeded ? "verified" : "failed",
        static_cast<unsigned long long>(result.TargetsPresent),
        static_cast<unsigned long long>(result.RecordsRemoved),
        static_cast<unsigned long long>(result.RecordsUpdated),
        static_cast<unsigned long long>(result.RecordsPreserved),
        static_cast<unsigned long long>(result.EntriesBefore),
        static_cast<unsigned long long>(result.EntriesAfter));
    if (result.Succeeded)
    {
        _state.ResetLastCompletedStage = ResetMutationStage::Doors;
        return true;
    }
    LOG_ERROR("Replay: %s reset denied before %s commit, door batch failed verification", _plan.FacilityName, _plan.TimelineDeviceShortName);
    return false;
}

/** Emits one bounded summary of the timeline device record mutation result. */
void FacilityResetCoordinator::LogTimelineDeviceCommitResult(
    const Replay::TimelineDeviceRegeneration::CommitResult& result)
{
    LOG_INFO("Replay: %s record reset = %s, removed = %s, removalAttempted = %s, postStateVerified = %s, entriesBeforeAfter = %llu/%llu, unrelatedPreserved = %llu", _plan.TimelineDeviceName,
        result.Succeeded ? "verified" : "failed",
        result.RecordRemoved ? "yes"
            : result.TargetWasPresent ? "not verified" : "no op already absent",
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
    Replay::FoundableRegeneration& foundables, bool disableDoorResets)
{
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    if (!_plan.ConfirmNoResidentTimelineDevice(_self, world))
    {
        LOG_WARN("Replay: %s reset denied before live mutation, %s residency is present or could not be verified", _plan.FacilityName, _plan.TimelineDeviceName);
        return false;
    }

    if (!disableDoorResets && !_plan.ConfirmNoResidentDoors(world))
    {
        LOG_WARN("Replay: %s reset denied before live mutation, a native %s door is resident or door cell residency could not be verified", _plan.FacilityName, _plan.FacilityName);
        return false;
    }

    if (!PrepareTimelineAndDoorBatches(gameState, timelineDevice, doors,
        disableDoorResets))
    {
        return false;
    }

    return PrepareEncounterRegenerationBatches(world, entityManager,
        selectedEnemyTargets, infections, foundables, disableDoorResets);
}

/** Prepares the generator and optional door records without changing persistent state. */
bool FacilityResetCoordinator::PrepareTimelineAndDoorBatches(
    SDK::ACrGameStateBase* gameState,
    Replay::TimelineDeviceRegeneration& timelineDevice,
    Replay::DoorRegeneration& doors, bool disableDoorResets)
{
    LOG_INFO("Replay: facility reset %s record preparation starting", _plan.TimelineDeviceName);
    if (!timelineDevice.Prepare(gameState))
    {
        LOG_WARN("Replay: %s reset denied before live mutation, %s record preparation failed", _plan.FacilityName, _plan.TimelineDeviceName);
        return false;
    }

    if (disableDoorResets)
    {
        LOG_INFO("Replay: %s door regeneration skipped by Debug.DisableDoorResets, other reset stages continue", _plan.FacilityName);
    }
    else if (!doors.Prepare(gameState))
    {
        LOG_WARN("Replay: %s reset denied before live mutation, complete door batch preparation failed", _plan.FacilityName);
        return false;
    }

    return true;
}

/** Stages cysts, optional door-controller records, and foundable inventories before mutation. */
bool FacilityResetCoordinator::PrepareEncounterRegenerationBatches(SDK::UWorld* world,
    void* entityManager, std::size_t selectedEnemyTargets,
    Replay::InfectionRegeneration& infections,
    Replay::FoundableRegeneration& foundables,
    bool disableDoorResets)
{
    LOG_INFO("Replay: facility reset infection regeneration preparation starting, selected ordinary enemy targets = %llu",
        static_cast<unsigned long long>(selectedEnemyTargets));
    if (!infections.Prepare(world, !disableDoorResets))
    {
        LOG_WARN("Replay: %s reset denied before live mutation, complete infection preparation failed", _plan.FacilityName);
        return false;
    }

    LOG_INFO("Replay: facility reset foundable regeneration preparation starting, selected ordinary enemy targets = %llu",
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
            LOG_INFO("Replay: foundable preflight deferred for retiring Mass representation placement = %08X-%08X-%08X-%08X, persistentId = %u, no live reset mutation occurred",
                spawnerGuid[0], spawnerGuid[1], spawnerGuid[2], spawnerGuid[3], persistentId);
        }
        LOG_WARN("Replay: %s reset denied before live mutation, complete foundable preparation failed", _plan.FacilityName);
        return false;
    }

    return true;
}
}
