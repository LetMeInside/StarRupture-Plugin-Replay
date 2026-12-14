/** Restores the authored FE1 station, timelines and completion provenance. */
#include "FE1Finale.h"
#include "FE1Facility.h"
#include "FE1Progression.h"
#include "FE1FinaleSpawnerCatalog.h"
#include "Facilities/FacilityDefinition.h"
#include "Native/NativeApi.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/Facility/FacilityOccupancy.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include "Services/Facility/FacilityVacancyLifecycle.h"
#include "Services/GameplayAuthorityService.h"
#include "Services/Regeneration/SpawnerRegeneration.h"
#include "Services/Regeneration/TimelineOperations.h"
#include "plugin_helpers.h"

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))

#include <algorithm>
#include <type_traits>
#include <cmath>
#include <cstring>
#include <vector>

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
#include "LevelSequence_classes.hpp"
#include "MassEntity_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
bool FE1Finale::_incompleteReplayRestorationPrepared = false;
std::uint8_t FE1Finale::_incompleteReplayTargetState = 0;
bool FE1Finale::_incompleteReplayTargetActivated = false;
std::uint64_t FE1Finale::_incompleteReplayWorldLoadIdentity = 0;
std::uint64_t FE1Finale::_incompleteReplayAttemptIdentity = 0;
SDK::UClass* FE1Finale::_timelineEventClass = nullptr;

/** Receives a prepared actor request after the native engine tick returns. */
void FE1Finale::RunPendingFinaleActorInitialization(void* context)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    const std::uint64_t continuationIdentity = static_cast<std::uint64_t>(
        reinterpret_cast<std::uintptr_t>(context));
    if (continuationIdentity == 0
        || continuationIdentity != facilityState.FinaleContinuationIdentity)
    {
        LOG_WARN("Replay: stale finale continuation rejected identity=%llu",
            static_cast<unsigned long long>(continuationIdentity));
        return;
    }
    SDK::ULevel* level = facilityState.FinaleReplayLevel;
    SDK::UWorld* world = facilityState.FinaleReplayWorld;
    facilityState.FinaleActorEvaluationQueued = false;
    facilityState.FinaleContinuationIdentity = 0;
    if (!IsFinaleActorInitializationArmed() || world == nullptr || level == nullptr
        || level != facilityState.FinaleReplayLevel || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || FacilityLifecycle::RuntimeSelf() == nullptr || FacilityLifecycle::RuntimeSelf()->hooks == nullptr
        || FacilityLifecycle::RuntimeSelf()->hooks->Engine == nullptr || FacilityLifecycle::RuntimeSelf()->hooks->Engine->IsGameThread == nullptr
        || !FacilityLifecycle::RuntimeSelf()->hooks->Engine->IsGameThread())
    {
        LOG_WARN("Replay: finale resident rearm deferred; prepared world or post-tick thread changed");
        return;
    }

    if (!Replay::FacilityInspection::IsLevelResidentInWorld(world, level))
    {
        facilityState.FinaleReplayLevel = nullptr;
        facilityState.FinaleActorBeginPlayMask = 0;
        LOG_INFO("Replay: finale resident rearm deferred; callback-supplied cell level streamed out before post-tick continuation");
        return;
    }

    if (_incompleteReplayRestorationPrepared && IsRestorationGenerationAlreadyApplied())
    {
        return;
    }

    if (_incompleteReplayRestorationPrepared)
    {
        ApplyIncompleteReplayRestorationToResidentActors(world, level);
    }
    else
    {
        ApplyPreparedFinaleToResidentActors(world, level);
    }
}

/** Arms one restoration only for the exact saved pre-finale stage and current authoritative load. */
bool FE1Finale::PrepareIncompleteReplayRestoration(SDK::UWorld* world,
    std::uint8_t targetState, bool targetActivated)
{
    if (world == nullptr)
    {
        return false;
    }

    const auto missingParts = static_cast<std::uint8_t>(SDK::ECrMegamachineDeviceState::MissingParts);
    const auto readyToStart = static_cast<std::uint8_t>(SDK::ECrMegamachineDeviceState::ReadyToStart);
    const bool validSavedStage = (targetState == missingParts && !targetActivated)
        || (targetState == readyToStart && targetActivated);
    if (!validSavedStage || !ArmIncompleteReplayRestoration(world, targetState, targetActivated))
    {
        return false;
    }

    SDK::ULevel* residentLevel = nullptr;
    auto& facilityState = FE1Facility::RuntimeState();
    facilityState.IncompleteReplayStreamingWatch = true;
    facilityState.IncompleteReplayCellResidencyKnown = true;
    facilityState.IncompleteReplayCellResident = false;
    if (facilityState.IncompleteReplayRestorationGeneration == 0)
    {
        facilityState.IncompleteReplayRestorationGeneration = 1;
    }
    if (FindResidentFinaleCell(world, &residentLevel) && residentLevel != nullptr)
    {
        facilityState.FinaleReplayLevel = residentLevel;
        facilityState.IncompleteReplayCellResident = true;
        return ApplyIncompleteReplayRestorationToResidentActors(world, residentLevel);
    }

    LOG_INFO("Replay: incomplete pre-finale stage retained; awaiting natural authored-cell BeginPlay callbacks state=%u activated=%s",
        static_cast<unsigned>(targetState), targetActivated ? "yes" : "no");
    return true;
}

/** Re-arms the natural actor handoff without repeating committed facility work. */
bool FE1Finale::ResumePendingFinaleHandoff(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    auto* gameState = world == nullptr ? nullptr
        : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    bool globalActive = false;
    const bool ownerStateValid = world != nullptr
        && world == FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        && GameplayAuthorityService::AllowsGameplayMutation(world)
        && gameState != nullptr && (*NativeApi::Functions().Mapped.ActorRole.In(gameState)) == SDK::ENetRole::ROLE_Authority
        && FE1Progression::IsForgottenEngineActive(gameState, &globalActive)
        && globalActive && FE1Progression::ReadStationRecord(gameState, &record)
        && record != nullptr && REPLAY_MAPPED_VALUE(TimelineDeviceActivated, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated))
        && REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State)) == SDK::ECrMegamachineDeviceState::Running
        && REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) == 0.0f
        && REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*) != nullptr
        && REPLAY_MAPPED_VALUE(RadiationLevel, REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*), decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated)) >= 0;
    if (!ownerStateValid)
    {
        LOG_WARN("Replay: saved pending finale handoff could not be resumed; exact Running/activated/zero station record or authority is unavailable");
        return false;
    }

    const int32_t radiation = REPLAY_MAPPED_VALUE(RadiationLevel,
        REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState,
            SDK::ACrMapMenuDataReplicationHelper*),
        decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated));
    ArmPendingFinaleHandoff(world, radiation);

    SDK::ULevel* residentLevel = nullptr;
    if (FindResidentFinaleCell(world, &residentLevel) && residentLevel != nullptr)
    {
        facilityState.FinaleReplayLevel = residentLevel;
        ApplyPreparedFinaleToResidentActors(world, residentLevel);
    }

    LOG_INFO("Replay: saved pending finale handoff resumed from native station record; ordinary regeneration and Mass retirement were not repeated");
    return true;
}

/** Restores only transient ownership for a handoff already represented by the native save record. */
void FE1Finale::ArmPendingFinaleHandoff(SDK::UWorld* world, int32_t radiation)
{
    auto& facilityState = FE1Facility::RuntimeState();
    CancelIncompleteReplayRestoration(nullptr);
    facilityState.FinaleReplayAttempted = true;
    facilityState.FinaleReplayPrepared = true;
    facilityState.FinaleReplayHandoffRetired = false;
    facilityState.FinaleReplayWorld = world;
    facilityState.FinaleReplayLevel = nullptr;
    facilityState.FinaleActorBeginPlayMask = 0;
    facilityState.FinaleChildTimelineMask = 0;
    facilityState.FinaleRadiationBefore = radiation;
    FacilityVacancyLifecycle::BeginFinaleHandoff(facilityState);
}

/** Adapts the shared completion read used by the exact finale-spawner selection. */
bool FE1Finale::ReadGlobalCompletion(SDK::ACrGameStateBase* gameState, bool* active)
{
    return FE1Progression::IsForgottenEngineActive(gameState, active);
}

/** Selects only identities present in the authored 42-GUID finale manifest. */
bool FE1Finale::ShouldResetFinaleSpawnerGuid(std::uint32_t a, std::uint32_t b,
    std::uint32_t c, std::uint32_t d, bool disableCommonAliens)
{
    (void)disableCommonAliens;
    const std::array<std::uint32_t, 4> candidate{a, b, c, d};
    const auto& finaleGuids = FE1FinaleSpawnerCatalog::GuidWords();
    return std::find(finaleGuids.begin(), finaleGuids.end(), candidate) != finaleGuids.end();
}

/** Matches only authored FE1 source and generated finale cell identities. */
bool FE1Finale::IsFinaleSpawnerResetCell(std::string_view cellName)
{
    return cellName == "03JM1CC1FKTV1XF8LLAK33GZ6"
        || cellName == "AYOFNATHQWXWUMWFVMYXDQWOB"
        || cellName == "3805HNIVPJ4QZD0DISUJO4TOI"
        || cellName == "LI_FE_1_LD2";
}

/** Recognizes only native local records proving the finale was started. */
bool FE1Finale::IsInterruptedFinaleStage(SDK::ECrMegamachineDeviceState state)
{
    return state == SDK::ECrMegamachineDeviceState::Starting
        || state == SDK::ECrMegamachineDeviceState::AlienFormDetected;
}

/** Latches any failure after a possibly partial finale-spawner mutation. */
bool FE1Finale::FailInterruptedFinaleRecovery(SDK::UWorld* world, const char* reason)
{
    auto& facilityState = FE1Facility::RuntimeState();
    facilityState.FinaleRecoveryPending = false;
    facilityState.FinaleRecoveryMutationStarted = true;
    facilityState.FinaleRecoveryAdmissionConsumed = true;
    LOG_ERROR("Replay: finale-only recovery partial or uncertain; world/load/attempt=%p/%llu/%llu latched reason=%s",
        static_cast<void*>(world), static_cast<unsigned long long>(facilityState.WorldLoadIdentity),
        static_cast<unsigned long long>(facilityState.FinaleRecoveryAttemptIdentity),
        reason == nullptr ? "unspecified" : reason);
    return false;
}

/** Tracks exact finale-cell unload and load edges for one pre-finale replay request. */
void FE1Finale::ObserveIncompleteReplayCellGeneration(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    if (!IsCurrentPreFinaleRestorationStage(world)
        && !RefreshIncompleteReplayTarget(world))
    {
        RetireIncompleteReplayStreamingWatch();
        return;
    }

    bool resident = false;
    if (!IsFinaleTimelineCellResident(world, &resident))
    {
        return;
    }
    if (!facilityState.IncompleteReplayCellResidencyKnown)
    {
        facilityState.IncompleteReplayCellResidencyKnown = true;
        facilityState.IncompleteReplayCellResident = resident;
        return;
    }

    if (facilityState.IncompleteReplayCellResident && !resident)
    {
        facilityState.FinaleReplayLevel = nullptr;
        facilityState.FinaleActorBeginPlayMask = 0;
        facilityState.FinaleActorEvaluationQueued = false;
        facilityState.FinaleContinuationIdentity = 0;
        facilityState.IncompleteReplayCellResident = false;
        LOG_INFO("Replay: incomplete replay finale cell unloaded; resident restoration generation retired");
        return;
    }

    if (!facilityState.IncompleteReplayCellResident && resident)
    {
        facilityState.IncompleteReplayCellResident = true;
        ++facilityState.IncompleteReplayRestorationGeneration;
        facilityState.FinaleReplayLevel = nullptr;
        facilityState.FinaleActorBeginPlayMask = 0;
        facilityState.FinaleActorEvaluationQueued = false;
        LOG_INFO("Replay: incomplete replay finale cell loaded; restoration generation=%llu",
            static_cast<unsigned long long>(facilityState.IncompleteReplayRestorationGeneration));
    }
}

/** Confirms the saved pre-finale stage remains eligible for streaming correction. */
bool FE1Finale::IsCurrentPreFinaleRestorationStage(SDK::UWorld* world)
{
    return _incompleteReplayRestorationPrepared
        && IsValidIncompleteReplayRestorationRequest(world,
            _incompleteReplayTargetState, _incompleteReplayTargetActivated);
}

/** Follows only native transitions between the exact two zero-checkpoint pre-finale stages. */
bool FE1Finale::RefreshIncompleteReplayTarget(SDK::UWorld* world)
{
    const FacilityRuntimeState& facilityState = FE1Facility::RuntimeState();
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    bool globalActive = false;
    if (world == nullptr || !GameplayAuthorityService::AllowsGameplayMutation(world)
        || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || facilityState.VacancyWorld != world || facilityState.WorldLoadIdentity == 0
        || _incompleteReplayWorldLoadIdentity != facilityState.WorldLoadIdentity
        || _incompleteReplayAttemptIdentity != facilityState.RegenerationAttemptIdentity
        || gameState == nullptr || (*NativeApi::Functions().Mapped.ActorRole.In(gameState)) != SDK::ENetRole::ROLE_Authority
        || !FE1Progression::IsForgottenEngineActive(gameState, &globalActive) || !globalActive
        || !FE1Progression::ReadStationRecord(gameState, &record) || record == nullptr
        || !std::isfinite(REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime))) || REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) != 0.0f)
    {
        return false;
    }

    const bool missingParts = REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State)) == SDK::ECrMegamachineDeviceState::MissingParts
        && !REPLAY_MAPPED_VALUE(TimelineDeviceActivated, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated));
    const bool readyToStart = REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State)) == SDK::ECrMegamachineDeviceState::ReadyToStart
        && REPLAY_MAPPED_VALUE(TimelineDeviceActivated, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated));
    if (!missingParts && !readyToStart)
    {
        return false;
    }

    _incompleteReplayTargetState = static_cast<std::uint8_t>(REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State)));
    _incompleteReplayTargetActivated = REPLAY_MAPPED_VALUE(TimelineDeviceActivated, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated));
    LOG_INFO("Replay: pre-finale streaming target advanced from authoritative station record state=%u activated=%s",
        static_cast<unsigned>(_incompleteReplayTargetState),
        _incompleteReplayTargetActivated ? "yes" : "no");
    return true;
}

/** Stops future replay correction after the native station leaves a pre-finale stage. */
void FE1Finale::RetireIncompleteReplayStreamingWatch()
{
    auto& facilityState = FE1Facility::RuntimeState();
    facilityState.IncompleteReplayStreamingWatch = false;
    _incompleteReplayRestorationPrepared = false;
    facilityState.FinaleReplayPrepared = false;
    facilityState.FinaleReplayLevel = nullptr;
    facilityState.FinaleActorBeginPlayMask = 0;
    LOG_INFO("Replay: pre-finale streaming restore retired after the native station stage advanced");
}

/** Detects an already restored actor residency generation without retaining actors. */
bool FE1Finale::IsRestorationGenerationAlreadyApplied()
{
    auto& facilityState = FE1Facility::RuntimeState();
    return facilityState.IncompleteReplayStreamingWatch
        && facilityState.IncompleteReplayRestoredGeneration
            == facilityState.IncompleteReplayRestorationGeneration;
}

/** Keeps stream restoration separate from the pending coordinator handoff flag. */
bool FE1Finale::IsFinaleActorInitializationArmed()
{
    auto& facilityState = FE1Facility::RuntimeState();
    return facilityState.FinaleReplayPrepared
        || (_incompleteReplayRestorationPrepared
            && facilityState.IncompleteReplayStreamingWatch);
}

/** Observes natural cell residency and rejects duplicate callbacks for a restored generation. */
bool FE1Finale::ShouldIgnoreRestoredActorCallback(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    if (_incompleteReplayRestorationPrepared
        && facilityState.IncompleteReplayStreamingWatch)
    {
        ObserveIncompleteReplayCellGeneration(world);
    }

    return _incompleteReplayRestorationPrepared
        && IsRestorationGenerationAlreadyApplied();
}

/** Keeps one callback continuation per resident finale level and rejects stale levels. */
bool FE1Finale::CanProcessFinaleActorCallback(SDK::AActor* actor,
    SDK::UWorld* world, SDK::ULevel** actorLevel)
{
    auto& facilityState = FE1Facility::RuntimeState();
    if (actorLevel == nullptr)
    {
        return false;
    }

    *actorLevel = actor == nullptr ? nullptr : actor->GetLevel();
    if (*actorLevel == nullptr
        || *NativeApi::Functions().Mapped.LevelOwningWorld.In(*actorLevel) != world)
    {
        return false;
    }

    if (!facilityState.FinaleActorEvaluationQueued)
    {
        return true;
    }

    if (*actorLevel == facilityState.FinaleReplayLevel)
    {
        return false;
    }

    if (facilityState.FinaleReplayLevel == nullptr
        || FacilityInspection::IsLevelResidentInWorld(world, facilityState.FinaleReplayLevel))
    {
        return false;
    }

    facilityState.FinaleActorEvaluationQueued = false;
    facilityState.FinaleContinuationIdentity = 0;
    facilityState.FinaleActorBeginPlayMask = 0;
    facilityState.FinaleReplayLevel = nullptr;
    LOG_INFO("Replay: stale finale continuation retired after its prior actor level streamed out");
    return true;
}

/** Arms the owner-approved finale-only restart for one exact started replay record. */
bool FE1Finale::PrepareInterruptedFinaleRecovery(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    if (facilityState.WorldLoadIdentity == 0
        || facilityState.IncompleteReplayRestorationFailed
        || !ReadInterruptedFinaleStationRecord(world, &record) || record == nullptr)
    {
        LOG_WARN("Replay: interrupted finale recovery denied; exact activated replay stage or authority is unavailable");
        return false;
    }

    if (facilityState.FinaleRecoveryAdmissionConsumed)
    {
        return facilityState.FinaleRecoveryPending
            && facilityState.FinaleReplayWorld == world
            && IsInterruptedFinaleRecoverySnapshotCurrent(world);
    }

    facilityState.FinaleReplayAttempted = true;
    facilityState.FinaleReplayWorld = world;
    facilityState.FinaleRecoveryWorldLoadIdentity = facilityState.WorldLoadIdentity;
    facilityState.FinaleRecoveryAttemptIdentity = facilityState.RegenerationAttemptIdentity;
    facilityState.FinaleRecoveryPending = true;
    facilityState.FinaleRecoveryMutationStarted = false;
    facilityState.FinaleRecoveryAdmissionConsumed = true;
    facilityState.FinaleRecoveryPriorActivated = REPLAY_MAPPED_VALUE(TimelineDeviceActivated, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated));
    facilityState.FinaleRecoveryPriorState = static_cast<std::uint8_t>(REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State)));
    facilityState.FinaleRecoveryPriorTime = REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime));
    LOG_INFO("Replay: interrupted finale restart armed world/load/attempt=%p/%llu/%llu stage=%u checkpoint=%.6f; awaiting one Outside and unloaded admission",
        static_cast<void*>(world), static_cast<unsigned long long>(facilityState.WorldLoadIdentity),
        static_cast<unsigned long long>(facilityState.FinaleRecoveryAttemptIdentity),
        static_cast<unsigned>(REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State))), REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)));
    return true;
}

/** Reconsiders a held finale transaction and tracks exact replay-cell generations. */
void FE1Finale::ObserveReplayCellResidency(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    if (world == nullptr || world != facilityState.VacancyWorld
        || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf()))
    {
        return;
    }

    ObserveSameSessionInterruptedFinale(world);
    if (world != facilityState.FinaleReplayWorld)
    {
        return;
    }

    if (facilityState.FinaleRecoveryPending)
    {
        ObserveInterruptedFinaleRecovery(world);
    }

    if (!facilityState.IncompleteReplayStreamingWatch
        || facilityState.FinaleRecoveryWorldLoadIdentity != facilityState.WorldLoadIdentity
        || facilityState.FinaleRecoveryAttemptIdentity != facilityState.RegenerationAttemptIdentity)
    {
        return;
    }

    ObserveIncompleteReplayCellGeneration(world);
}

/** Arms same-session recovery at the first safe unloaded and Outside observation. */
void FE1Finale::ObserveSameSessionInterruptedFinale(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    if (world == nullptr || !GameplayAuthorityService::AllowsGameplayMutation(world)
        || facilityState.RegenerationAttemptIdentity == 0
        || !facilityState.FinaleReplayAttempted
        || (facilityState.FinaleReplayPrepared && !facilityState.FinaleReplayHandoffRetired)
        || facilityState.FinaleRecoveryAdmissionConsumed
        || facilityState.FinaleRecoveryMutationStarted
        || facilityState.IncompleteReplayRestorationFailed
        || facilityState.IncompleteReplayStreamingWatch)
    {
        return;
    }

    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    if (!ReadInterruptedFinaleStationRecord(world, &record) || record == nullptr
        || !IsInterruptedFinaleRecoveryObservationReady(world))
    {
        return;
    }

    PrepareInterruptedFinaleRecovery(world);
}

/** Retries the single approved mutation only after all exact finale cells are unloaded. */
void FE1Finale::ObserveInterruptedFinaleRecovery(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    if (!facilityState.FinaleRecoveryPending
        || facilityState.FinaleRecoveryWorldLoadIdentity != facilityState.WorldLoadIdentity
        || facilityState.FinaleRecoveryAttemptIdentity != facilityState.RegenerationAttemptIdentity)
    {
        return;
    }

    if (!IsInterruptedFinaleRecoverySnapshotCurrent(world))
    {
        facilityState.FinaleRecoveryPending = false;
        LOG_WARN("Replay: stale interrupted-finale recovery rejected; station progression changed after the request was armed");
        return;
    }

    if (!IsInterruptedFinaleRecoveryObservationReady(world))
    {
        return;
    }

    if (!ApplyInterruptedFinaleRecovery(world))
    {
        if (IsInterruptedFinaleRecoverySnapshotCurrent(world)
            && !IsInterruptedFinaleRecoveryAdmissionReady(world))
        {
            return;
        }

        facilityState.FinaleRecoveryPending = false;
        LOG_WARN("Replay: interrupted finale recovery ended without retry; preflight or mutation did not verify");
        return;
    }

    facilityState.FinaleRecoveryPending = false;

    facilityState.IncompleteReplayStreamingWatch = true;
    facilityState.IncompleteReplayRestorationGeneration = 1;
    facilityState.IncompleteReplayRestoredGeneration = 0;
    facilityState.IncompleteReplayCellResidencyKnown = true;
    facilityState.IncompleteReplayCellResident = false;
    PrepareIncompleteReplayRestoration(world,
        static_cast<std::uint8_t>(SDK::ECrMegamachineDeviceState::ReadyToStart), true);
}

/** Requires supported authority, Outside occupancy and the four recovery cells unloaded. */
bool FE1Finale::IsInterruptedFinaleRecoveryAdmissionReady(SDK::UWorld* world)
{
    if (world == nullptr || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf()))
    {
        return false;
    }

    const AggregateOccupancySnapshot occupancy = FacilityOccupancy::ReadAggregate(
        world, FE1Facility::Definition());
    if (!occupancy.RosterComplete || occupancy.Classification != OccupancyResult::Outside
        || !FacilityInspection::AreAuthoredCellsUnloaded(world, FE1Facility::IsResetRelevantCell))
    {
        return false;
    }

    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    return ReadInterruptedFinaleStationRecord(world, &record)
        && record != nullptr;
}

/** Defers polling until the shared observer confirms the authoritative aggregate Outside state. */
bool FE1Finale::IsInterruptedFinaleRecoveryObservationReady(SDK::UWorld* world)
{
    const auto& facilityState = FE1Facility::RuntimeState();
    if (world == nullptr || world != facilityState.VacancyWorld
        || !facilityState.VacancyOccupancyKnown || !facilityState.VacancyObservationActive
        || facilityState.VacancyOccupied)
    {
        return false;
    }

    return FacilityInspection::AreAuthoredCellsUnloaded(world, FE1Facility::IsResetRelevantCell);
}

/** Keeps request validity separate while requiring current transaction admission. */
bool FE1Finale::IsInterruptedFinaleRecoveryMutationAdmitted(SDK::UWorld* world)
{
    return IsInterruptedFinaleRecoverySnapshotCurrent(world)
        && IsInterruptedFinaleRecoveryAdmissionReady(world);
}

/** Reads only an exact activated started-stage record from the authoritative FE1 world. */
bool FE1Finale::ReadInterruptedFinaleStationRecord(SDK::UWorld* world,
    SDK::FMegamachineTimelineDeviceSaveData** record)
{
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    bool globalActive = false;
    return world != nullptr && GameplayAuthorityService::AllowsGameplayMutation(world)
        && world == FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        && gameState != nullptr && (*NativeApi::Functions().Mapped.ActorRole.In(gameState)) == SDK::ENetRole::ROLE_Authority
        && FE1Progression::IsForgottenEngineActive(gameState, &globalActive) && globalActive
        && FE1Progression::ReadStationRecord(gameState, record) && record != nullptr
        && REPLAY_MAPPED_VALUE(TimelineDeviceActivated, &*record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated)) && std::isfinite(REPLAY_MAPPED_VALUE(TimelineDeviceTime, &*record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)))
        && REPLAY_MAPPED_VALUE(TimelineDeviceTime, &*record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) >= 0.0f && IsInterruptedFinaleStage(REPLAY_MAPPED_VALUE(TimelineDeviceState, &*record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State)));
}

/** Rejects changed station evidence before or after any native finale mutation. */
bool FE1Finale::IsInterruptedFinaleRecoverySnapshotCurrent(SDK::UWorld* world)
{
    const auto& facilityState = FE1Facility::RuntimeState();
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    bool globalActive = false;
    return world != nullptr && world == facilityState.FinaleReplayWorld
        && facilityState.WorldLoadIdentity != 0
        && facilityState.FinaleRecoveryPending
        && world == FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        && facilityState.FinaleRecoveryWorldLoadIdentity == facilityState.WorldLoadIdentity
        && facilityState.FinaleRecoveryAttemptIdentity == facilityState.RegenerationAttemptIdentity
        && gameState != nullptr && (*NativeApi::Functions().Mapped.ActorRole.In(gameState)) == SDK::ENetRole::ROLE_Authority
        && FE1Progression::IsForgottenEngineActive(gameState, &globalActive) && globalActive
        && FE1Progression::ReadStationRecord(gameState, &record) && record != nullptr
        && REPLAY_MAPPED_VALUE(TimelineDeviceActivated, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated)) == facilityState.FinaleRecoveryPriorActivated
        && static_cast<std::uint8_t>(REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State))) == facilityState.FinaleRecoveryPriorState
        && REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) == facilityState.FinaleRecoveryPriorTime;
}

/** Applies only the verified finale GUID selection, preserving every unrelated record. */
bool FE1Finale::ApplyInterruptedFinaleRecovery(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    if (!IsInterruptedFinaleRecoveryMutationAdmitted(world))
    {
        LOG_WARN("Replay: finale-only recovery preflight rejected; native started-stage evidence changed");
        return false;
    }

    auto* gameState = static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    if (gameState == nullptr || REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*) == nullptr)
    {
        LOG_WARN("Replay: finale-only recovery preflight rejected; authoritative radiation evidence is unavailable");
        return false;
    }

    const auto priorState = static_cast<SDK::ECrMegamachineDeviceState>(
        facilityState.FinaleRecoveryPriorState);
    const float priorTime = facilityState.FinaleRecoveryPriorTime;
    const int32_t priorRadiation = REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*) != nullptr
        ? REPLAY_MAPPED_VALUE(RadiationLevel, REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*), decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated)) : -1;
    std::size_t resetCount = 0;
    if (priorRadiation < 0
        || !ResetInterruptedFinaleSpawners(world, true, priorRadiation, &resetCount))
    {
        if (!facilityState.FinaleRecoveryMutationStarted)
        {
            LOG_WARN("Replay: finale-only recovery rejected before native writes; selected spawner/Mass preflight failed");
        }
        return false;
    }

    facilityState.FinaleRecoveryMutationStarted = true;
    if (!PublishInterruptedFinaleRestart(world, priorState, priorTime, priorRadiation))
    {
        return FailInterruptedFinaleRecovery(world, "native progression changed after spawner unregister");
    }

    LOG_INFO("Replay: finale-only restart published world/load/attempt=%p/%llu/%llu activated ReadyToStart at checkpoint zero; selected finale GUIDs=%llu, unrelated progression preserved",
        static_cast<void*>(world), static_cast<unsigned long long>(facilityState.WorldLoadIdentity),
        static_cast<unsigned long long>(facilityState.FinaleRecoveryAttemptIdentity),
        static_cast<unsigned long long>(resetCount));
    return true;
}

/** Preflights and unregisters only the selected 42 finale identities. */
bool FE1Finale::ResetInterruptedFinaleSpawners(SDK::UWorld* world,
    bool globalActive, int32_t priorRadiation, std::size_t* resetCount)
{
    if (resetCount == nullptr)
    {
        return false;
    }

    SpawnerResetSelection selection{};
    selection.AuthoredGuidCount = FE1FinaleSpawnerCatalog::GuidWords().size();
    selection.ShouldResetFinishedGuid = ShouldResetFinaleSpawnerGuid;
    selection.IsResidentCell = IsFinaleSpawnerResetCell;
    selection.ReadCompletion = ReadGlobalCompletion;
    SpawnerRegeneration spawners(FacilityLifecycle::RuntimeSelf(), selection);
    SDK::UMassEnemySpawnSubsystem* subsystem = nullptr;
    void* finishedGuids = nullptr;
    std::size_t selectedCount = 0;
    std::vector<std::array<std::uint32_t, 4>> selectedGuids;
    std::vector<std::array<std::uint32_t, 4>> preservedGuids;
    if (!ConfirmNoInterruptedFinaleMassWork(world, &spawners)
        || !spawners.PrepareSpawnerBatch(world, &subsystem, &finishedGuids,
            &selectedCount, &selectedGuids, &preservedGuids, false)
        || !spawners.PreflightSpawnerBatch(world, selectedCount, selectedGuids))
    {
        LOG_WARN("Replay: finale-only recovery rejected before native writes; selected spawner/Mass preflight failed");
        return false;
    }

    if (!IsInterruptedFinaleRecoveryMutationAdmitted(world))
    {
        LOG_INFO("Replay: interrupted finale recovery admission changed during native preflight; request retained for revalidation");
        return false;
    }

    *resetCount = selectedGuids.size();
    FE1Facility::RuntimeState().FinaleRecoveryMutationStarted = true;
    if (!spawners.ApplyFinishedSpawnerReset(world, subsystem, finishedGuids,
            selectedGuids, preservedGuids, globalActive, priorRadiation))
    {
        return FailInterruptedFinaleRecovery(world,
            "42-GUID native unregister was partial or uncertain");
    }
    return true;
}

/** Requires clean native Mass ownership for every one of the 42 finale identities. */
bool FE1Finale::ConfirmNoInterruptedFinaleMassWork(SDK::UWorld* world,
    SpawnerRegeneration* spawners)
{
    if (spawners == nullptr)
    {
        return false;
    }

    const auto& catalog = FE1FinaleSpawnerCatalog::GuidWords();
    std::vector<std::array<std::uint32_t, 4>> allFinaleGuids(catalog.begin(), catalog.end());
    std::size_t activeEntities = 0;
    std::size_t invalidHandles = 0;
    std::size_t pendingRequests = 0;
    return spawners->InspectRegisteredSpawnerEntities(world, allFinaleGuids,
            &activeEntities, &invalidHandles)
        && spawners->InspectPendingSpawnRequests(world, allFinaleGuids, &pendingRequests)
        && activeEntities == 0 && invalidHandles == 0 && pendingRequests == 0;
}

/** Revalidates permanent progress and writes the native activated ReadyToStart record. */
bool FE1Finale::PublishInterruptedFinaleRestart(SDK::UWorld* world,
    SDK::ECrMegamachineDeviceState priorState, float priorTime, int32_t priorRadiation)
{
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    bool globalActive = false;
    if (world == nullptr || !GameplayAuthorityService::AllowsGameplayMutation(world)
        || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || gameState == nullptr || (*NativeApi::Functions().Mapped.ActorRole.In(gameState)) != SDK::ENetRole::ROLE_Authority
        || !FE1Progression::ReadStationRecord(gameState, &record) || record == nullptr
        || REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State)) != priorState || REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) != priorTime
        || !REPLAY_MAPPED_VALUE(TimelineDeviceActivated, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated)) || !FE1Progression::IsForgottenEngineActive(gameState, &globalActive)
        || !globalActive || REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*) == nullptr
        || REPLAY_MAPPED_VALUE(RadiationLevel, REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*), decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated)) != priorRadiation
        || !IsInterruptedFinaleRecoveryMutationAdmitted(world))
    {
        return false;
    }

    REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State)) = SDK::ECrMegamachineDeviceState::ReadyToStart;
    REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) = 0.0f;
    return REPLAY_MAPPED_VALUE(TimelineDeviceActivated, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated))
        && REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State)) == SDK::ECrMegamachineDeviceState::ReadyToStart
        && REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) == 0.0f;
}

/** Captures the exact native stage and rejects non-authoritative or stale replay context. */
bool FE1Finale::ArmIncompleteReplayRestoration(SDK::UWorld* world,
    std::uint8_t targetState, bool targetActivated)
{
    auto& facilityState = FE1Facility::RuntimeState();
    facilityState.FinaleReplayAttempted = true;
    facilityState.FinaleReplayPrepared = true;
    facilityState.FinaleReplayHandoffRetired = false;
    facilityState.FinaleReplayWorld = world;
    facilityState.FinaleRecoveryWorldLoadIdentity = facilityState.WorldLoadIdentity;
    facilityState.FinaleRecoveryAttemptIdentity = facilityState.RegenerationAttemptIdentity;
    facilityState.FinaleReplayLevel = nullptr;
    facilityState.FinaleActorBeginPlayMask = 0;
    facilityState.FinaleChildTimelineMask = 0;
    auto* gameState = static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    facilityState.FinaleRadiationBefore = gameState != nullptr
        && REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*) != nullptr
        ? REPLAY_MAPPED_VALUE(RadiationLevel, REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*), decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated)) : -1;
    _incompleteReplayRestorationPrepared = true;
    _incompleteReplayTargetState = targetState;
    _incompleteReplayTargetActivated = targetActivated;
    _incompleteReplayWorldLoadIdentity = facilityState.WorldLoadIdentity;
    _incompleteReplayAttemptIdentity = facilityState.RegenerationAttemptIdentity;
    if (IsValidIncompleteReplayRestorationRequest(world, targetState, targetActivated))
    {
        return true;
    }

    CancelIncompleteReplayRestoration(world);
    facilityState.FinaleReplayPrepared = false;
    LOG_WARN("Replay: incomplete replay restoration denied; exact saved pre-finale context is unavailable");
    return false;
}

/** Cancels only the matching world's pending pre-finale restoration. */
void FE1Finale::CancelIncompleteReplayRestoration(SDK::UWorld* world)
{
    auto& facilityState = FE1Facility::RuntimeState();
    if (world != nullptr && facilityState.FinaleReplayWorld != world)
    {
        return;
    }

    _incompleteReplayRestorationPrepared = false;
    _incompleteReplayTargetState = 0;
    _incompleteReplayTargetActivated = false;
    _incompleteReplayWorldLoadIdentity = 0;
    _incompleteReplayAttemptIdentity = 0;
    facilityState.IncompleteReplayStreamingWatch = false;
    facilityState.IncompleteReplayCellResidencyKnown = false;
    facilityState.IncompleteReplayCellResident = false;
    facilityState.FinaleActorBeginPlayMask = 0;
    facilityState.FinaleReplayLevel = nullptr;
    facilityState.FinaleRecoveryPending = false;
    facilityState.FinaleRecoveryWorldLoadIdentity = 0;
    facilityState.FinaleRecoveryAttemptIdentity = 0;
}

/** Requires authoritative global completion and an unchanged zero-checkpoint stage record. */
bool FE1Finale::IsValidIncompleteReplayRestorationRequest(SDK::UWorld* world,
    std::uint8_t targetState, bool targetActivated)
{
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    const FacilityRuntimeState& facilityState = FE1Facility::RuntimeState();
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    bool globalActive = false;
    return world != nullptr && GameplayAuthorityService::AllowsGameplayMutation(world)
        && world == FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        && facilityState.VacancyWorld == world && facilityState.WorldLoadIdentity != 0
        && _incompleteReplayWorldLoadIdentity == facilityState.WorldLoadIdentity
        && _incompleteReplayAttemptIdentity == facilityState.RegenerationAttemptIdentity
        && gameState != nullptr && (*NativeApi::Functions().Mapped.ActorRole.In(gameState)) == SDK::ENetRole::ROLE_Authority
        && FE1Progression::IsForgottenEngineActive(gameState, &globalActive) && globalActive
        && FE1Progression::ReadStationRecord(gameState, &record) && record != nullptr
        && static_cast<std::uint8_t>(REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State))) == targetState
        && REPLAY_MAPPED_VALUE(TimelineDeviceActivated, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated)) == targetActivated && std::isfinite(REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)))
        && REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) == 0.0f;
}

/** Finds one loaded authored station cell without searching actors outside that cell. */
bool FE1Finale::FindResidentFinaleCell(SDK::UWorld* world, SDK::ULevel** level)
{
    if (world == nullptr || level == nullptr || (*NativeApi::Functions().Mapped.WorldLevels.In(world)).Num() == 0)
    {
        return false;
    }

    *level = nullptr;
    for (SDK::ULevel* candidate : (*NativeApi::Functions().Mapped.WorldLevels.In(world)))
    {
        std::string packageName;
        if (candidate == nullptr || (*NativeApi::Functions().Mapped.LevelOwningWorld.In(candidate)) != world
            || !FacilityInspection::GetLevelCellPackageName(candidate, &packageName))
        {
            return false;
        }

        if (packageName != "3805HNIVPJ4QZD0DISUJO4TOI")
        {
            continue;
        }

        if (*level != nullptr || !FacilityInspection::IsLevelResidentInWorld(world, candidate))
        {
            return false;
        }

        *level = candidate;
    }

    return true;
}

/** Observes the exact authored station cell without requiring other FE1 cells to unload. */
bool FE1Finale::IsFinaleTimelineCellResident(SDK::UWorld* world, bool* resident)
{
    if (world == nullptr || resident == nullptr || (*NativeApi::Functions().Mapped.WorldLevels.In(world)).Num() == 0)
    {
        return false;
    }

    *resident = false;
    for (SDK::ULevel* level : (*NativeApi::Functions().Mapped.WorldLevels.In(world)))
    {
        std::string packageName;
        if (level == nullptr || (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) != world
            || !FacilityInspection::GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        if (packageName != "3805HNIVPJ4QZD0DISUJO4TOI"
            || !FacilityInspection::IsLevelResidentInWorld(world, level))
        {
            continue;
        }

        if (*resident)
        {
            return false;
        }

        *resident = true;
    }

    return true;
}

/** Applies the prepared restore to the callback-supplied authored cell after native initialization. */
bool FE1Finale::ApplyIncompleteReplayRestorationToResidentActors(SDK::UWorld* world,
    SDK::ULevel* level)
{
    auto& facilityState = FE1Facility::RuntimeState();
    SDK::ACrMegamachineMainEngine* station = nullptr;
    std::array<SDK::ACrTimelineEvent*, 3> children{};
    const bool residentActorsFound = CollectResidentFinaleActors(world, level, &station, &children);
    const bool requestCurrent = _incompleteReplayRestorationPrepared
        && _incompleteReplayWorldLoadIdentity == facilityState.WorldLoadIdentity
        && _incompleteReplayAttemptIdentity == facilityState.RegenerationAttemptIdentity
        && world == facilityState.FinaleReplayWorld;
    if (!residentActorsFound || !requestCurrent)
    {
        return false;
    }

    if (!ValidateIncompleteReplayRestoration(world, station, children)
        || !ConfirmNoFinaleSpawnerWork(world))
    {
        LOG_WARN("Replay: pre-finale restoration denied; native stage or pristine finale timeline evidence changed");
        CancelIncompleteReplayRestoration(world);
        facilityState.FinaleReplayPrepared = false;
        return false;
    }

    return ResetIncompleteReplayTimelines(world, station, children);
}

/** Validates the exact saved local stage and every timeline-owned spawner array before rewind. */
bool FE1Finale::ValidateIncompleteReplayRestoration(SDK::UWorld* world,
    SDK::ACrMegamachineMainEngine* station,
    const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines)
{
    auto& facilityState = FE1Facility::RuntimeState();
    if (!IsValidIncompleteReplayRestorationRequest(world, _incompleteReplayTargetState,
            _incompleteReplayTargetActivated)
        || _incompleteReplayWorldLoadIdentity != facilityState.WorldLoadIdentity
        || _incompleteReplayAttemptIdentity != facilityState.RegenerationAttemptIdentity
        || station == nullptr || !IsExactFinaleStation(station) || station->bIsLoading
        || station->bWasActivated != _incompleteReplayTargetActivated
        || static_cast<std::uint8_t>(station->State) != _incompleteReplayTargetState
        || (REPLAY_MAPPED_VALUE(TimelineCurrentState, station, decltype(SDK::ACrTimelineEvent::CurrentState)) != SDK::ECrTimelineState::Stopped
            && REPLAY_MAPPED_VALUE(TimelineCurrentState, station, decltype(SDK::ACrTimelineEvent::CurrentState)) != SDK::ECrTimelineState::Completed)
        || REPLAY_MAPPED_VALUE(RegisteredSpawners, station, decltype(SDK::ACrTimelineEvent::RegisteredSpawners)).Num() != 0 || REPLAY_MAPPED_VALUE(ActiveSpawners, station, decltype(SDK::ACrTimelineEvent::ActiveSpawners)).Num() != 0)
    {
        return false;
    }

    for (SDK::ACrTimelineEvent* timeline : childTimelines)
    {
        if (timeline == nullptr
            || (REPLAY_MAPPED_VALUE(TimelineCurrentState, timeline, decltype(SDK::ACrTimelineEvent::CurrentState)) != SDK::ECrTimelineState::Stopped
                && REPLAY_MAPPED_VALUE(TimelineCurrentState, timeline, decltype(SDK::ACrTimelineEvent::CurrentState)) != SDK::ECrTimelineState::Completed)
            || REPLAY_MAPPED_VALUE(RegisteredSpawners, timeline, decltype(SDK::ACrTimelineEvent::RegisteredSpawners)).Num() != 0 || REPLAY_MAPPED_VALUE(ActiveSpawners, timeline, decltype(SDK::ACrTimelineEvent::ActiveSpawners)).Num() != 0)
        {
            return false;
        }
    }

    return true;
}

/** Rewinds only pristine native finale sequences and republishes their saved pre-finale stage. */
bool FE1Finale::ResetIncompleteReplayTimelines(SDK::UWorld* world,
    SDK::ACrMegamachineMainEngine* station,
    const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines)
{
    SDK::UFunction* stateSetter = FindVerifiedStationStateSetter(station);
    if (!stateSetter)
    {
        LOG_WARN("Replay: incomplete replay restoration deferred; authored station setter layout unavailable");
        return false;
    }

    auto& facilityState = FE1Facility::RuntimeState();
    for (std::size_t index = 0; index < childTimelines.size(); ++index)
    {
        if (!TimelineOperations::ResetInactiveTimeline(childTimelines[index]))
        {
            return FailIncompleteReplayRestoration(world, "child timeline reset failed after preflight");
        }
    }

    if (!TimelineOperations::ResetInactiveTimeline(station)
        || !SetIncompleteReplayStationState(station, stateSetter))
    {
        return FailIncompleteReplayRestoration(world, "parent timeline or authored station setter failed");
    }

    station->SaveMachineState();
    if (!VerifyIncompleteReplayRestoration(world, station))
    {
        return FailIncompleteReplayRestoration(world, "native station record did not verify after publication");
    }

    facilityState.IncompleteReplayRestoredGeneration =
        facilityState.IncompleteReplayRestorationGeneration;
    facilityState.FinaleReplayPrepared = false;
    facilityState.FinaleReplayHandoffRetired = true;
    LOG_INFO("Replay: incomplete replay pre-finale stage restored for resident generation=%llu state=%u activated=%s; permanent progression and Core submission were preserved",
        static_cast<unsigned long long>(facilityState.IncompleteReplayRestoredGeneration),
        static_cast<unsigned>(_incompleteReplayTargetState),
        _incompleteReplayTargetActivated ? "yes" : "no");
    return true;
}

/** Calls the exact authored station setter while retaining native activation and Core state. */
bool FE1Finale::SetIncompleteReplayStationState(
    SDK::ACrMegamachineMainEngine* station, SDK::UFunction* stateSetter)
{
    std::uint64_t stateParameter = _incompleteReplayTargetState;
    station->ProcessEvent(stateSetter, &stateParameter);
    return static_cast<std::uint8_t>(station->State) == _incompleteReplayTargetState
        && station->bWasActivated == _incompleteReplayTargetActivated;
}

/** Verifies the saved stage, zero checkpoint and unchanged permanent world progression. */
bool FE1Finale::VerifyIncompleteReplayRestoration(SDK::UWorld* world,
    SDK::ACrMegamachineMainEngine* station)
{
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    bool globalActive = false;
    const bool recordKnown = FE1Progression::ReadStationRecord(gameState, &record);
    const bool progressionKnown = FE1Progression::IsForgottenEngineActive(gameState, &globalActive);
    const int32_t radiation = gameState != nullptr && REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*) != nullptr
        ? REPLAY_MAPPED_VALUE(RadiationLevel, REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*), decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated)) : -1;
    return station != nullptr && station->GetProgress() == 0.0f
        && recordKnown && record != nullptr
        && static_cast<std::uint8_t>(REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State))) == _incompleteReplayTargetState
        && REPLAY_MAPPED_VALUE(TimelineDeviceActivated, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated)) == _incompleteReplayTargetActivated
        && REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) == 0.0f && progressionKnown && globalActive
        && radiation >= 0 && radiation == FE1Facility::RuntimeState().FinaleRadiationBefore;
}

/** Retires this world-scoped attempt after any partial or uncertain native mutation. */
bool FE1Finale::FailIncompleteReplayRestoration(SDK::UWorld* world,
    const char* reason)
{
    auto& facilityState = FE1Facility::RuntimeState();
    LOG_ERROR("Replay: incomplete replay restoration failed or became uncertain; attempt remains latched reason=%s",
        reason != nullptr ? reason : "unknown");
    _incompleteReplayRestorationPrepared = false;
    _incompleteReplayWorldLoadIdentity = 0;
    _incompleteReplayAttemptIdentity = 0;
    facilityState.IncompleteReplayRestorationFailed = true;
    facilityState.IncompleteReplayStreamingWatch = false;
    facilityState.IncompleteReplayCellResidencyKnown = false;
    facilityState.IncompleteReplayCellResident = false;
    facilityState.FinaleReplayPrepared = false;
    facilityState.FinaleReplayLevel = nullptr;
    facilityState.FinaleContinuationIdentity = 0;
    facilityState.FinaleActorEvaluationQueued = false;
    (void)world;
    return false;
}

/** Checks finale owner, residency, requests, handles and active AI before ordinary writes. */
bool FE1Finale::PreflightFinaleReplayForWorld(SDK::UWorld* world)
{
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    int32_t radiation = -1;
    if (world == nullptr || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || !FE1Progression::HasSharedRegenerationAdmission(world)
        || !InspectFinaleReplayOwnerState(world, &record, &radiation))
    {
        LOG_WARN("Replay: coordinated reset denied before ordinary writes; finale owner admission failed");
        return false;
    }

    std::size_t residentActors = 0;
    if (!InspectFinaleCellResidency(world, &residentActors) || residentActors != 0)
    {
        LOG_WARN("Replay: coordinated reset denied before ordinary writes; finale cell actors remain resident or unreadable count=%llu",
            static_cast<unsigned long long>(residentActors));
        return false;
    }

    const std::vector<std::array<std::uint32_t, 4>> finaleGuids(
        FE1Facility::Definition().FinaleSpawnerGuids.begin(),
        FE1Facility::Definition().FinaleSpawnerGuids.end());
    if (!FE1Progression::OrdinarySpawnerOperations()
        .PreflightInactiveSpawnerRetirement(world, finaleGuids))
    {
        return false;
    }

    LOG_INFO("Replay: coordinated finale preflight passed terminal-station-state=%d time=%.6f Active=yes radiation=%d resident-finale-actors=0 selected-GUIDs=%llu",
        static_cast<int32_t>(REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State))), REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)), radiation,
        static_cast<unsigned long long>(finaleGuids.size()));
    return true;
}

/** Prepares only the existing station record after the full unloaded-case gate passes. */
bool FE1Finale::PrepareFinaleReplayForWorld(SDK::UWorld* world)
{
    CancelIncompleteReplayRestoration(nullptr);
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    facilityState.FinaleReplayAttempted = true;
    facilityState.FinaleReplayWorld = world;
    facilityState.FinaleReplayLevel = nullptr;
    facilityState.FinaleActorBeginPlayMask = 0;
    if (world == nullptr || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf()))
    {
        LOG_WARN("Replay: finale reset denied; authoritative world is unavailable");
        return false;
    }

    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    int32_t radiation = -1;
    if (!FE1Progression::HasSharedRegenerationAdmission(world)
        || !InspectFinaleReplayOwnerState(world, &record, &radiation))
    {
        LOG_WARN("Replay: finale reset denied; shared regeneration admission or completed station record is unverified");
        return false;
    }

    std::size_t residentActors = 0;
    if (!InspectFinaleCellResidency(world, &residentActors) || residentActors != 0)
    {
        LOG_WARN("Replay: finale reset denied; authored station, child, or finale spawner actors are resident or their levels are unreadable count=%llu",
            static_cast<unsigned long long>(residentActors));
        return false;
    }

    if (!RetireInactiveFinaleSpawnerWork(world))
    {
        LOG_WARN("Replay: finale reset denied; native timeline-owned spawner state is not clean");
        return false;
    }

    return ApplyFinaleReplayPreparation(world, record, radiation);
}

/** Holds station interaction closed until its resident timeline set is ready. */
bool FE1Finale::ApplyFinaleReplayPreparation(SDK::UWorld* world,
    SDK::FMegamachineTimelineDeviceSaveData* record, int32_t radiation)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (world == nullptr || record == nullptr || radiation < 0)
    {
        return false;
    }

    SDK::FMegamachineTimelineDeviceSaveData* currentRecord = nullptr;
    int32_t currentRadiation = -1;
    if (!InspectFinaleReplayOwnerState(world, &currentRecord, &currentRadiation)
        || currentRecord != record || currentRadiation != radiation)
    {
        LOG_WARN("Replay: finale resident handoff denied; authoritative native state changed");
        return false;
    }

    REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State)) = SDK::ECrMegamachineDeviceState::Running;
    REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) = 0.0f;
    facilityState.FinaleRadiationBefore = radiation;
    facilityState.FinaleReplayPrepared = true;
    facilityState.FinaleReplayHandoffRetired = false;
    FacilityVacancyLifecycle::BeginFinaleHandoff(facilityState);
    facilityState.FinaleChildTimelineMask = 0;
    LOG_INFO("Replay: finale reset preparation passed; station record held Running at time 0 while the original restore path settles, global Active=yes radiation=%d; awaiting natural station and three child BeginPlay callbacks",
        radiation);
    if (!VerifyPreparedFinaleState(world, radiation, false))
    {
        facilityState.FinaleReplayPrepared = false;
        facilityState.PreparedFinaleHandoffIdentity = 0;
        LOG_WARN("Replay: finale reset denied after preparation; authoritative state verification failed");
        return false;
    }

    return true;
}

/** Validates the exact completed station record and untouched global progression. */
bool FE1Finale::InspectFinaleReplayOwnerState(SDK::UWorld* world,
    SDK::FMegamachineTimelineDeviceSaveData** record, int32_t* radiation)
{
    if (world == nullptr || record == nullptr || radiation == nullptr)
    {
        return false;
    }

    auto* gameState = static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    bool globalActive = false;
    const bool recordKnown = FE1Progression::ReadStationRecord(gameState, record);
    const bool completionKnown = FE1Progression::IsForgottenEngineActive(gameState, &globalActive);
    *radiation = gameState != nullptr && REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*) != nullptr
        ? REPLAY_MAPPED_VALUE(RadiationLevel, REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*), decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated)) : -1;
    const bool eligible = world == FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        && GameplayAuthorityService::AllowsGameplayMutation(world) && gameState != nullptr
        && (*NativeApi::Functions().Mapped.ActorRole.In(gameState)) == SDK::ENetRole::ROLE_Authority && completionKnown && globalActive
        && recordKnown && *record != nullptr
        && FE1Progression::IsCompletedStationRecord(**record) && *radiation >= 0;
    if (!eligible)
    {
        LOG_WARN("Replay: finale owner preflight supported-authority=%s Active=%s station-record=%s activated=%s state=%d time=%.3f radiation=%d",
            GameplayAuthorityService::AllowsGameplayMutation(world) ? "yes" : "no",
            completionKnown && globalActive ? "yes" : "no",
            recordKnown ? "present" : "missing",
            *record != nullptr && REPLAY_MAPPED_VALUE(TimelineDeviceActivated, &*record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated)) ? "yes" : "no",
            *record != nullptr ? static_cast<int32_t>(REPLAY_MAPPED_VALUE(TimelineDeviceState, &*record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State))) : -1,
            *record != nullptr ? REPLAY_MAPPED_VALUE(TimelineDeviceTime, &*record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) : -1.0f, *radiation);
    }

    return eligible;
}

/** Requires pristine final-spawner state for incomplete-save restoration only. */
bool FE1Finale::ConfirmNoFinaleSpawnerWork(SDK::UWorld* world)
{
    if (world == nullptr)
    {
        return false;
    }

    const std::vector<std::array<std::uint32_t, 4>> finaleGuids(
        FE1Facility::Definition().FinaleSpawnerGuids.begin(),
        FE1Facility::Definition().FinaleSpawnerGuids.end());
    SDK::UMassEnemySpawnSubsystem* subsystem =
        NativeApi::Functions().GetMassEnemySpawnSubsystem(world);
    void* finishedGuids = nullptr;
    std::size_t activeEntities = 0;
    std::size_t invalidHandles = 0;
    std::size_t pendingRequests = 0;
    auto spawners = FE1Progression::OrdinarySpawnerOperations();
    return subsystem != nullptr
        && spawners.ReadFinishedSpawnerGuids(subsystem, &finishedGuids)
        && spawners.CountGuidSnapshot(finishedGuids, finaleGuids) == 0
        && spawners.InspectRegisteredSpawnerEntities(world, finaleGuids,
            &activeEntities, &invalidHandles)
        && spawners.InspectPendingSpawnRequests(world, finaleGuids, &pendingRequests)
        && activeEntities == 0 && invalidHandles == 0 && pendingRequests == 0;
}

/** Retires inactive finale Mass owners and verifies handles, observers, and requests. */
bool FE1Finale::RetireInactiveFinaleSpawnerWork(SDK::UWorld* world)
{
    if (world == nullptr)
    {
        LOG_WARN("Replay: finale native preflight unavailable; authoritative world is missing");
        return false;
    }

    std::vector<std::array<std::uint32_t, 4>> finaleGuids(
        Replay::FE1Facility::Definition().FinaleSpawnerGuids.begin(),
        Replay::FE1Facility::Definition().FinaleSpawnerGuids.end());
    auto spawners = FE1Progression::OrdinarySpawnerOperations();
    if (!spawners.RetireInactiveSpawnerBatch(world, finaleGuids))
    {
        LOG_ERROR("Replay: inactive timeline-owned Mass retirement failed; finale station rearm stopped");
        return false;
    }

    std::size_t pendingRequests = 0;
    if (!spawners.InspectPendingSpawnRequests(world, finaleGuids, &pendingRequests))
    {
        LOG_WARN("Replay: finale native preflight unavailable; pending spawn request collection could not be inspected");
        return false;
    }

    LOG_INFO("Replay: timeline-owned finale retirement complete GUIDs=%llu pending-requests=%llu; Mass handles and observer registrations verified by native retirement",
        static_cast<unsigned long long>(finaleGuids.size()),
        static_cast<unsigned long long>(pendingRequests));
    return pendingRequests == 0;
}

/** Counts resident finale actors from the direct, SDK-validated ULevel::Actors array. */
bool FE1Finale::InspectFinaleCellResidency(SDK::UWorld* world,
    std::size_t* residentFinaleActors)
{
    if (world == nullptr || residentFinaleActors == nullptr)
    {
        return false;
    }

    *residentFinaleActors = 0;
    for (SDK::ULevel* level : (*NativeApi::Functions().Mapped.WorldLevels.In(world)))
    {
        std::string packageName;
        if (!Replay::FacilityInspection::GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        if (!Replay::FE1Facility::Definition().IsFinaleCell(packageName.c_str()))
        {
            continue;
        }

        const auto* actors = NativeApi::Functions().LevelActorsField.In(level);
        if (actors == nullptr || !CountResidentFinaleActors(actors, residentFinaleActors))
        {
            return false;
        }
    }

    return true;
}

/** Counts only the exact station, three child sequences, and 42 finale spawner GUIDs. */
bool FE1Finale::CountResidentFinaleActors(const UC::TArray<SDK::AActor*>* actors,
    std::size_t* residentFinaleActors)
{
    if (actors == nullptr || residentFinaleActors == nullptr)
    {
        return false;
    }

    for (int32_t index = 0; index < actors->Num(); ++index)
    {
        SDK::AActor* actor = actors->operator[](index);
        if (actor == nullptr || actor->Class == nullptr)
        {
            continue;
        }

        const std::string className = actor->Class->GetName();
        if (className == "BP_EngineControlStation_Sequencer_C")
        {
            ++*residentFinaleActors;
        }
        else if (GetFinaleChildTimelineIndex(actor) >= 0)
        {
            ++*residentFinaleActors;
        }
        else if (Replay::FacilityInspection::IsActorClass(actor, "CrAISpawner"))
        {
            SDK::FGuid guid{};
            if (!Replay::FacilityInspection::ReadSpawnerGuid(static_cast<SDK::ACrAISpawner*>(actor), &guid))
            {
                return false;
            }

            if (IsFinaleSpawnerGuid(guid))
            {
                ++*residentFinaleActors;
            }
        }
    }

    return true;
}

/** Compares a native GUID to the verified finale-only admission manifest. */
bool FE1Finale::IsFinaleSpawnerGuid(const SDK::FGuid& spawnerGuid)
{
    const std::array<std::uint32_t, 4> words{
        static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
        static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
    const auto& finaleGuids = Replay::FE1Facility::Definition().FinaleSpawnerGuids;
    return std::find(finaleGuids.begin(), finaleGuids.end(), words) != finaleGuids.end();
}

/** Collects one exact station and one placed child actor for each authored wave. */
bool FE1Finale::CollectResidentFinaleActors(SDK::UWorld* world,
    SDK::ULevel* level,
    SDK::ACrMegamachineMainEngine** station,
    std::array<SDK::ACrTimelineEvent*, 3>* childTimelines)
{
    if (world == nullptr || level == nullptr || station == nullptr || childTimelines == nullptr)
    {
        return false;
    }

    *station = nullptr;
    childTimelines->fill(nullptr);
    if (!Replay::FacilityInspection::IsLevelResidentInWorld(world, level))
    {
        return false;
    }

    std::string packageName;
    if (!Replay::FacilityInspection::GetLevelCellPackageName(level, &packageName)
        || packageName != "3805HNIVPJ4QZD0DISUJO4TOI"
        || !InspectOneFinaleCellLevel(level, station, childTimelines))
    {
        return false;
    }

    if (*station == nullptr
        || std::find(childTimelines->begin(), childTimelines->end(), nullptr) != childTimelines->end())
    {
        LOG_INFO("Replay: finale resident set incomplete; station=%s waves=%s%s%s",
            *station != nullptr ? "present" : "missing",
            (*childTimelines)[0] != nullptr ? "1" : "-",
            (*childTimelines)[1] != nullptr ? "2" : "-",
            (*childTimelines)[2] != nullptr ? "3" : "-");
        return false;
    }

    return true;
}

/** Reads the direct SDK actor array from the supplied, already-resident finale level. */
bool FE1Finale::InspectOneFinaleCellLevel(SDK::ULevel* level,
    SDK::ACrMegamachineMainEngine** station,
    std::array<SDK::ACrTimelineEvent*, 3>* childTimelines)
{
    if (level == nullptr)
    {
        return false;
    }

    const auto* actors = NativeApi::Functions().LevelActorsField.In(level);
    return actors != nullptr && CollectOneFinaleCellActors(actors, station, childTimelines);
}

/** Adds exact resident station and child actors while rejecting duplicates. */
bool FE1Finale::CollectOneFinaleCellActors(const UC::TArray<SDK::AActor*>* actors,
    SDK::ACrMegamachineMainEngine** station,
    std::array<SDK::ACrTimelineEvent*, 3>* childTimelines)
{
    if (actors == nullptr || station == nullptr || childTimelines == nullptr)
    {
        return false;
    }

    for (int32_t index = 0; index < actors->Num(); ++index)
    {
        SDK::AActor* actor = actors->operator[](index);
        if (!CollectFinaleActor(actor, station, childTimelines))
        {
            return false;
        }
    }

    return true;
}

/** Adds one station or wave actor after checking its exact authored identity. */
bool FE1Finale::CollectFinaleActor(SDK::AActor* actor,
    SDK::ACrMegamachineMainEngine** station,
    std::array<SDK::ACrTimelineEvent*, 3>* childTimelines)
{
    if (actor == nullptr || actor->Class == nullptr || station == nullptr
        || childTimelines == nullptr)
    {
        return true;
    }

    const std::string className = actor->Class->GetName();
    if (className == "BP_EngineControlStation_Sequencer_C")
    {
        if (*station != nullptr || !IsExactFinaleStation(actor))
        {
            LOG_WARN("Replay: finale resident scan found a duplicate station or station GUID mismatch");
            return false;
        }

        *station = static_cast<SDK::ACrMegamachineMainEngine*>(actor);
        return true;
    }

    const int32_t childIndex = GetFinaleChildTimelineIndex(actor);
    if (childIndex < 0)
    {
        return true;
    }

    if ((*childTimelines)[childIndex] != nullptr)
    {
        LOG_WARN("Replay: finale resident scan found duplicate authored child timeline index=%d", childIndex + 1);
        return false;
    }

    (*childTimelines)[childIndex] = static_cast<SDK::ACrTimelineEvent*>(actor);
    return true;
}

/** Resolves the exact placed wave index from its existing sequence actor relationship. */
int32_t FE1Finale::GetFinaleChildTimelineIndex(const SDK::AActor* actor)
{
    if (!IsNativeTimelineEventActor(actor))
    {
        return -1;
    }

    const std::string className = actor->Class->GetName();
    if (className.find("BP_MainEngine_Event_WavE_") != 0)
    {
        return -1;
    }

    const auto* sequenceActor = static_cast<const SDK::ALevelSequenceActor*>(actor);
    if (sequenceActor->LevelSequenceAsset == nullptr)
    {
        return -1;
    }

    const std::string assetName = sequenceActor->LevelSequenceAsset->GetName();
    if (assetName == "LS_FE_MainEngineActivation_Wave_1")
    {
        return 0;
    }

    if (assetName == "LS_FE_MainEngineActivation_Wave_2")
    {
        return 1;
    }

    if (assetName == "LS_FE_MainEngineActivation_Wave_3")
    {
        return 2;
    }

    return -1;
}

/** Resolves CrTimelineEvent once and filters callbacks through bounded class ancestry. */
bool FE1Finale::IsNativeTimelineEventActor(const SDK::AActor* actor)
{
    if (actor == nullptr || actor->Class == nullptr)
    {
        return false;
    }

    if (_timelineEventClass == nullptr)
    {
        IPluginSelf* self = FacilityLifecycle::RuntimeSelf();
        if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
            || !NativeApi::BindAssetLookup(*self->hooks->Engine))
        {
            return Replay::FacilityInspection::IsActorClass(actor, "CrTimelineEvent");
        }

        const auto& lookup = NativeApi::AssetLookup();
        SDK::UPackage* package = lookup.FindPackageByName(nullptr, L"/Script/Chimera");
        if (package == nullptr)
        {
            return Replay::FacilityInspection::IsActorClass(actor, "CrTimelineEvent");
        }

        _timelineEventClass = static_cast<SDK::UClass*>(
            lookup.FindObjectByName(nullptr, package, L"CrTimelineEvent", false));
        if (_timelineEventClass == nullptr)
        {
            return Replay::FacilityInspection::IsActorClass(actor, "CrTimelineEvent");
        }
    }

    for (SDK::UStruct* currentClass = actor->Class; currentClass != nullptr;
        currentClass = currentClass->SuperStruct)
    {
        if (currentClass == _timelineEventClass)
        {
            return true;
        }
    }

    return false;
}

/** Verifies that a supplied station is the known authored instance, not a class peer. */
bool FE1Finale::IsExactFinaleStation(const SDK::AActor* actor)
{
    if (actor == nullptr || actor->Class == nullptr
        || actor->Class->GetName() != "BP_EngineControlStation_Sequencer_C")
    {
        return false;
    }

    const auto* station = static_cast<const SDK::ACrMegamachineMainEngine*>(actor);
    return static_cast<std::uint32_t>(station->Guid.A) == 0xF1406BABu
        && static_cast<std::uint32_t>(station->Guid.B) == 0x4354DEA6u
        && static_cast<std::uint32_t>(station->Guid.C) == 0x91B4FA9Fu
        && static_cast<std::uint32_t>(station->Guid.D) == 0xE5D0CD88u;
}

/** Validates the complete resident actor set before rewinding any sequence. */
bool FE1Finale::ValidateResidentFinaleActors(
    SDK::ACrMegamachineMainEngine* station,
    const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines)
{
    if (station == nullptr || !IsExactFinaleStation(station))
    {
        LOG_WARN("Replay: finale resident preflight denied; exact placed station identity is unavailable");
        return false;
    }

    if (!station->bWasActivated || REPLAY_MAPPED_VALUE(ItemNeededToUnlock, station, decltype(SDK::ACrMegamachineMainEngine::ItemNeededToUnlock)).Get() == nullptr
        || station->State != SDK::ECrMegamachineDeviceState::Running || station->bIsLoading
        || REPLAY_MAPPED_VALUE(TimelineCurrentState, station, decltype(SDK::ACrTimelineEvent::CurrentState)) != SDK::ECrTimelineState::Stopped
        || REPLAY_MAPPED_VALUE(RegisteredSpawners, station, decltype(SDK::ACrTimelineEvent::RegisteredSpawners)).Num() != 0 || REPLAY_MAPPED_VALUE(ActiveSpawners, station, decltype(SDK::ACrTimelineEvent::ActiveSpawners)).Num() != 0)
    {
        LOG_WARN("Replay: finale station preflight activated=%s prerequisite=%s native-state=%d loading=%s timeline-state=%d registered/active=%d/%d",
            station->bWasActivated ? "yes" : "no",
            REPLAY_MAPPED_VALUE(ItemNeededToUnlock, station, decltype(SDK::ACrMegamachineMainEngine::ItemNeededToUnlock)).Get() != nullptr ? "present" : "missing",
            static_cast<int32_t>(station->State), station->bIsLoading ? "yes" : "no",
            static_cast<int32_t>(REPLAY_MAPPED_VALUE(TimelineCurrentState, station, decltype(SDK::ACrTimelineEvent::CurrentState))), REPLAY_MAPPED_VALUE(RegisteredSpawners, station, decltype(SDK::ACrTimelineEvent::RegisteredSpawners)).Num(),
            REPLAY_MAPPED_VALUE(ActiveSpawners, station, decltype(SDK::ACrTimelineEvent::ActiveSpawners)).Num());
        return false;
    }

    for (std::size_t index = 0; index < childTimelines.size(); ++index)
    {
        SDK::ACrTimelineEvent* timeline = childTimelines[index];
        if (timeline != nullptr && REPLAY_MAPPED_VALUE(TimelineCurrentState, timeline, decltype(SDK::ACrTimelineEvent::CurrentState)) == SDK::ECrTimelineState::Stopped
            && REPLAY_MAPPED_VALUE(RegisteredSpawners, timeline, decltype(SDK::ACrTimelineEvent::RegisteredSpawners)).Num() == 0 && REPLAY_MAPPED_VALUE(ActiveSpawners, timeline, decltype(SDK::ACrTimelineEvent::ActiveSpawners)).Num() == 0)
        {
            continue;
        }

        LOG_WARN("Replay: finale child preflight index=%llu timeline-state=%d registered/active=%d/%d",
            static_cast<unsigned long long>(index + 1),
            timeline != nullptr ? static_cast<int32_t>(REPLAY_MAPPED_VALUE(TimelineCurrentState, timeline, decltype(SDK::ACrTimelineEvent::CurrentState))) : -1,
            timeline != nullptr ? REPLAY_MAPPED_VALUE(RegisteredSpawners, timeline, decltype(SDK::ACrTimelineEvent::RegisteredSpawners)).Num() : -1,
            timeline != nullptr ? REPLAY_MAPPED_VALUE(ActiveSpawners, timeline, decltype(SDK::ACrTimelineEvent::ActiveSpawners)).Num() : -1);
        return false;
    }

    return true;
}

/** Resets each original wave timeline and records one successful initialization per wave. */
bool FE1Finale::RearmResidentFinaleChildren(
    const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    for (std::size_t index = 0; index < childTimelines.size(); ++index)
    {
        const std::uint8_t childBit = static_cast<std::uint8_t>(1u << index);
        if ((facilityState.FinaleChildTimelineMask & childBit) != 0)
        {
            continue;
        }

        if (!TimelineOperations::ResetStoppedTimeline(childTimelines[index]))
        {
            LOG_WARN("Replay: finale reset denied; authored child timeline failed its Stopped/zero-playhead validation");
            return false;
        }

        facilityState.FinaleChildTimelineMask = static_cast<std::uint8_t>(facilityState.FinaleChildTimelineMask | childBit);
        LOG_INFO("Replay: original finale child timeline %llu reset and checkpointed at zero through native timeline operations",
            static_cast<unsigned long long>(index + 1));
    }

    return facilityState.FinaleChildTimelineMask == 0x07;
}

/** Applies the prepared rearm once the exact station and all three waves are resident. */
bool FE1Finale::ApplyPreparedFinaleToResidentActors(SDK::UWorld* world,
    SDK::ULevel* level)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    SDK::ACrMegamachineMainEngine* station = nullptr;
    std::array<SDK::ACrTimelineEvent*, 3> children{};
    if (!CollectResidentFinaleActors(world, level, &station, &children))
    {
        LOG_INFO("Replay: finale resident initialization waiting for the exact station and all three original wave actors");
        return false;
    }

    if (!VerifyPreparedFinaleState(world, facilityState.FinaleRadiationBefore, false))
    {
        LOG_WARN("Replay: finale resident rearm denied; prepared station record or global progression changed before actor initialization");
        facilityState.FinaleReplayPrepared = false;
        facilityState.PreparedFinaleHandoffIdentity = 0;
        return false;
    }

    if (!ValidateResidentFinaleActors(station, children))
    {
        LOG_WARN("Replay: finale resident rearm denied; station prerequisite, loading, timeline state, or owned spawner arrays are inconsistent");
        facilityState.FinaleReplayPrepared = false;
        facilityState.PreparedFinaleHandoffIdentity = 0;
        return false;
    }

    if (!RearmResidentFinaleChildren(children))
    {
        return false;
    }

    if (!RearmResidentFinaleStation(world, station))
    {
        facilityState.FinaleReplayPrepared = false;
        facilityState.PreparedFinaleHandoffIdentity = 0;
        return false;
    }

    return CompletePreparedFinaleHandoff(world, level);
}

/** Finishes the native rearm and retains a bounded watch for later cell generations. */
bool FE1Finale::CompletePreparedFinaleHandoff(SDK::UWorld* world, SDK::ULevel* level)
{
    auto& facilityState = FE1Facility::RuntimeState();
    const bool continuityArmed = ArmReplayStreamingContinuity(world, level);
    facilityState.FinaleReplayPrepared = false;
    facilityState.PreparedFinaleHandoffIdentity = 0;
    facilityState.FinaleReplayHandoffRetired = true;
    if (!continuityArmed)
    {
        LOG_WARN("Replay: regenerated replay succeeded, but same-session streaming correction could not be armed");
    }

    LOG_INFO("Replay: local Control Station core requirement restored and original finale timelines reset; ready for native core acceptance before ACTIVATE");
    if (facilityState.RegenerationCooldownExpired
        && facilityState.RegenerationCooldownIdentity != 0)
    {
        LOG_INFO("Replay: FE1 vacancy regeneration succeeded after natural station and child-timeline handoff attempt=%llu",
            static_cast<unsigned long long>(facilityState.RegenerationAttemptIdentity));
        FacilityVacancyLifecycle::RetireRegenerationCooldown(facilityState);
    }

    return true;
}

/** Watches the regenerated pre-finale stage across future natural cell lifetimes. */
bool FE1Finale::ArmReplayStreamingContinuity(SDK::UWorld* world, SDK::ULevel* level)
{
    auto& facilityState = FE1Facility::RuntimeState();
    const auto missingParts = static_cast<std::uint8_t>(
        SDK::ECrMegamachineDeviceState::MissingParts);
    if (!ArmIncompleteReplayRestoration(world, missingParts, false))
    {
        return false;
    }

    facilityState.FinaleReplayLevel = level;
    facilityState.FinaleActorBeginPlayMask = 0x0F;
    facilityState.IncompleteReplayStreamingWatch = true;
    facilityState.IncompleteReplayCellResidencyKnown = true;
    facilityState.IncompleteReplayCellResident = true;
    facilityState.IncompleteReplayRestorationGeneration = 1;
    facilityState.IncompleteReplayRestoredGeneration = 1;
    facilityState.FinaleReplayPrepared = false;
    facilityState.FinaleReplayHandoffRetired = true;
    LOG_INFO("Replay: same-session FE1 streaming continuity armed world/load/attempt=%p/%llu/%llu",
        static_cast<void*>(world), static_cast<unsigned long long>(facilityState.WorldLoadIdentity),
        static_cast<unsigned long long>(facilityState.RegenerationAttemptIdentity));
    return true;
}

/** Rewinds the parent and restores the local station's authored core requirement. */
bool FE1Finale::RearmResidentFinaleStation(SDK::UWorld* world,
    SDK::ACrMegamachineMainEngine* station)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    SDK::UFunction* stateSetter = FindVerifiedStationStateSetter(station);
    if (world == nullptr || !stateSetter || facilityState.FinaleChildTimelineMask != 0x07
        || !TimelineOperations::ResetStoppedTimeline(station)
        || !SetFinaleStationMissingParts(station, stateSetter))
    {
        return false;
    }

    station->SaveMachineState();
    if (!VerifyPreparedFinaleState(world, facilityState.FinaleRadiationBefore, true))
    {
        LOG_WARN("Replay: finale reset denied after resident rearm; station record or global progression verification failed");
        return false;
    }

    return true;
}

/** Resolves the exact placed Blueprint setter using only the supplied station's class metadata. */
SDK::UFunction* FE1Finale::FindVerifiedStationStateSetter(SDK::ACrMegamachineMainEngine* station)
{
    if (station == nullptr || !IsExactFinaleStation(station) || station->Class == nullptr)
    {
        return nullptr;
    }

    SDK::UFunction* stateSetter = station->Class->GetFunction(
        "BP_EngineControlStation_Sequencer_C", "SetState");
    return NativeApi::VerifyBlueprintInput(stateSetter, NativeApi::BlueprintInputLayout::DeviceState)
        ? stateSetter : nullptr;
}

/** Dispatches the verified station setter with the native missing-parts enum value. */
bool FE1Finale::SetFinaleStationMissingParts(
    SDK::ACrMegamachineMainEngine* station, SDK::UFunction* stateSetter)
{
    std::uint64_t stateParameter = static_cast<std::uint8_t>(
        SDK::ECrMegamachineDeviceState::MissingParts);
    station->ProcessEvent(stateSetter, &stateParameter);
    station->bWasActivated = false;
    return station->State == SDK::ECrMegamachineDeviceState::MissingParts
        && !station->bWasActivated;
}

/** Confirms local station phase and unchanged Active/radiation after each preparation stage. */
bool FE1Finale::VerifyPreparedFinaleState(SDK::UWorld* world,
    int32_t radiationBefore, bool localCoreRequirementRestored)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    bool globalActive = false;
    const bool completionKnown = FE1Progression::IsForgottenEngineActive(gameState, &globalActive);
    const bool recordKnown = FE1Progression::ReadStationRecord(gameState, &record);
    const int32_t radiationAfter = gameState != nullptr
        && REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*) != nullptr
        ? REPLAY_MAPPED_VALUE(RadiationLevel, REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState, SDK::ACrMapMenuDataReplicationHelper*), decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated)) : -1;
    const SDK::ECrMegamachineDeviceState expectedState = localCoreRequirementRestored
        ? SDK::ECrMegamachineDeviceState::MissingParts
        : facilityState.FinaleChildTimelineMask == 0x07
            ? SDK::ECrMegamachineDeviceState::ReadyToStart
            : SDK::ECrMegamachineDeviceState::Running;
    const bool stationActivationValid = record != nullptr
        && REPLAY_MAPPED_VALUE(TimelineDeviceActivated, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated)) != localCoreRequirementRestored;
    const bool stationRecordValid = recordKnown && record != nullptr && stationActivationValid
        && REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State)) == expectedState && REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) == 0.0f;
    LOG_INFO("Replay: finale state verification station=%s local-core-required=%s record-state=%d time=%.3f FE-active=%s radiation-before/after=%d/%d",
        stationRecordValid ? "valid" : "invalid",
        localCoreRequirementRestored ? "yes" : "no",
        record != nullptr ? static_cast<int32_t>(REPLAY_MAPPED_VALUE(TimelineDeviceState, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State))) : -1,
        record != nullptr ? REPLAY_MAPPED_VALUE(TimelineDeviceTime, record, decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)) : -1.0f,
        completionKnown && globalActive ? "Active" : "changed/unknown",
        radiationBefore, radiationAfter);
    return completionKnown && globalActive && stationRecordValid
        && radiationBefore >= 0 && radiationAfter == radiationBefore;
}

/** Queues one post-tick scan after all four original finale actors begin play. */
void FE1Finale::ObserveFacilityTimelineBeginPlay(SDK::AActor* actor)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (!IsFinaleActorInitializationArmed() || facilityState.FinaleReplayWorld == nullptr || actor == nullptr
        || FacilityLifecycle::RuntimeSelf() == nullptr || FacilityLifecycle::RuntimeSelf()->hooks == nullptr
        || FacilityLifecycle::RuntimeSelf()->hooks->Engine == nullptr || FacilityLifecycle::RuntimeSelf()->hooks->Engine->PostToGameThread == nullptr)
    {
        return;
    }

    const std::uint8_t actorBit = BeginPlayActorBit(actor);
    if (actorBit == 0)
    {
        return;
    }

    if (ShouldIgnoreRestoredActorCallback(facilityState.FinaleReplayWorld))
    {
        return;
    }

    SDK::ULevel* actorLevel = nullptr;
    if (!CanProcessFinaleActorCallback(actor, facilityState.FinaleReplayWorld, &actorLevel)
        || (_incompleteReplayRestorationPrepared
            && (_incompleteReplayWorldLoadIdentity != facilityState.WorldLoadIdentity
                || _incompleteReplayAttemptIdentity != facilityState.RegenerationAttemptIdentity)))
    {
        LOG_WARN("Replay: stale finale actor initialization rejected before changing the active restoration request");
        return;
    }

    std::string packageName;
    SDK::ULevel* level = nullptr;
    const bool allActorsObserved = RecordFinaleActorBeginPlay(actor, actorBit, &level, &packageName);
    if (level == nullptr)
    {
        return;
    }

    if (!_incompleteReplayRestorationPrepared && !allActorsObserved)
    {
        return;
    }

    facilityState.FinaleActorEvaluationQueued = true;
    const std::uint64_t continuationIdentity = FacilityVacancyLifecycle::BeginFinaleContinuation(facilityState);
    void* continuationContext = reinterpret_cast<void*>(
        static_cast<std::uintptr_t>(continuationIdentity));
    LOG_INFO("Replay: exact finale actor BeginPlay observed in cell=%s; queueing bounded %s inspection",
        packageName.c_str(), _incompleteReplayRestorationPrepared
            ? "pre-finale restoration" : "resident rearm");
    FacilityLifecycle::RuntimeSelf()->hooks->Engine->PostToGameThread(RunPendingFinaleActorInitialization,
        continuationContext);
}

/** Records one exact finale callback role and its shared callback-supplied level. */
bool FE1Finale::RecordFinaleActorBeginPlay(SDK::AActor* actor, std::uint8_t actorBit,
    SDK::ULevel** levelForContinuation, std::string* packageName)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (actor == nullptr || actor->Class == nullptr || levelForContinuation == nullptr
        || packageName == nullptr)
    {
        return false;
    }

    if (actorBit == 0)
    {
        return false;
    }

    SDK::UWorld* world = facilityState.FinaleReplayWorld;
    SDK::ULevel* level = actor->GetLevel();
    if (level == nullptr || (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) != world
        || !Replay::FacilityInspection::GetLevelCellPackageName(level, packageName)
        || *packageName != "3805HNIVPJ4QZD0DISUJO4TOI")
    {
        LOG_WARN("Replay: finale BeginPlay actor denied; its direct level relationship is not the expected original generated cell");
        facilityState.FinaleReplayPrepared = false;
        facilityState.PreparedFinaleHandoffIdentity = 0;
        return false;
    }

    if (facilityState.FinaleReplayLevel != nullptr && facilityState.FinaleReplayLevel != level)
    {
        if (Replay::FacilityInspection::IsLevelResidentInWorld(world, facilityState.FinaleReplayLevel))
        {
            LOG_WARN("Replay: finale BeginPlay actors resolved to more than one resident level");
            facilityState.FinaleReplayPrepared = false;
            facilityState.PreparedFinaleHandoffIdentity = 0;
            return false;
        }

        facilityState.FinaleActorBeginPlayMask = 0;
    }

    facilityState.FinaleReplayLevel = level;
    facilityState.FinaleActorBeginPlayMask = static_cast<std::uint8_t>(facilityState.FinaleActorBeginPlayMask | actorBit);
    *levelForContinuation = level;
    return facilityState.FinaleActorBeginPlayMask == 0x0F;
}

std::uint8_t FE1Finale::BeginPlayActorBit(const SDK::AActor* actor)
{
    if (!IsNativeTimelineEventActor(actor))
    {
        return 0;
    }

    if (actor->Class->GetName() == "BP_EngineControlStation_Sequencer_C")
    {
        return 0x01;
    }

    const int32_t childIndex = GetFinaleChildTimelineIndex(actor);
    return childIndex >= 0 ? static_cast<std::uint8_t>(1u << (childIndex + 1)) : 0;
}
}
