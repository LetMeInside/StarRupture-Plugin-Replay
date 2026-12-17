/** Implements FE1 finale Mass admission, native identity checks, and regeneration notification. */
#include "FE1Finale.h"
#include "Services/Diagnostics/DebugPerformanceInstrumentation.h"
#include "FE1DeviceTargets.h"
#include "FE1Facility.h"
#include "FE1FinaleSpawnerCatalog.h"
#include "FE1Progression.h"
#include "Config/Config.h"
#include "Facilities/FacilityDefinition.h"
#include "Native/NativeApi.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include "Services/GameplayAuthorityService.h"
#include "Services/Presentation/CompletionPresentationNetwork.h"
#include "Services/Regeneration/SpawnerRegeneration.h"
#include "Services/Regeneration/TimelineDeviceRegeneration.h"
#include "plugin_helpers.h"

#include <array>
#include <cstdint>
#ifdef _DEBUG
#include <string>
#endif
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
#pragma pop_macro("max")
#pragma pop_macro("min")

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<Type*>(NativeApi::Functions().Mapped.Field.In(Object)))

namespace Replay
{
std::uint64_t FE1Finale::_notifiedWorldLoadIdentity = 0;
std::uint64_t FE1Finale::_notifiedRegenerationAttemptIdentity = 0;
#ifdef _DEBUG
IPluginSelf* FE1Finale::_eventAlienSuppressionSelf = nullptr;
HookHandle FE1Finale::_timelineEventOnPlayHook = nullptr;
HookHandle FE1Finale::_timelineEventOnCompletedHook = nullptr;
FE1Finale::TimelineEventCallback FE1Finale::_originalTimelineEventOnPlay = nullptr;
FE1Finale::TimelineEventCallback FE1Finale::_originalTimelineEventOnCompleted = nullptr;
#endif

/** Preflights the exact completed station and all authored finale Mass work. */
bool FE1Finale::PreflightNativeRegeneration(SDK::UWorld* world)
{
    int32_t radiation = -1;
    if (world == nullptr
        || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || !GameplayAuthorityService::AllowsGameplayMutation(world)
        || !FE1Progression::HasSharedRegenerationAdmission(world)
        || !InspectNativeRegenerationOwnerState(world, &radiation))
    {
        LOG_WARN("Replay: coordinated reset denied before native writes, FE1 finale owner preflight failed");
        return false;
    }

    const std::vector<std::array<std::uint32_t, 4>> finaleGuids(
        FE1FinaleSpawnerCatalog::GuidWords().begin(),
        FE1FinaleSpawnerCatalog::GuidWords().end());
    if (!FE1Progression::OrdinarySpawnerOperations()
        .PreflightInactiveSpawnerRetirement(world, finaleGuids))
    {
        LOG_WARN("Replay: coordinated reset denied before native writes, finale Mass retirement preflight failed");
        return false;
    }

    LOG_INFO("Replay: FE1 native regeneration preflight passed Active = yes, radiation = %d, finaleMassIdentities = %llu",
        radiation, static_cast<unsigned long long>(finaleGuids.size()));
    return true;
}

/** Requires native Active and helper agreement with the exact activated Running station. */
bool FE1Finale::InspectNativeRegenerationOwnerState(SDK::UWorld* world,
    int32_t* radiation)
{
    if (world == nullptr || radiation == nullptr)
    {
        return false;
    }

    auto* gameState = static_cast<SDK::ACrGameStateBase*>(
        (*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    SDK::ECrMegamachineState nativeState = SDK::ECrMegamachineState::Undefined;
    auto* mapHelper = gameState != nullptr
        ? REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState,
            SDK::ACrMapMenuDataReplicationHelper*) : nullptr;
    auto* progressionHelper = gameState != nullptr
        ? REPLAY_MAPPED_VALUE(GameStateForgottenEngineHelper, gameState,
            SDK::ACrForgottenEngineReplicationHelper*) : nullptr;
    if (!NativeApi::ReadForgottenEngineState(world, &nativeState)
        || mapHelper == nullptr || progressionHelper == nullptr
        || !FE1Progression::ReadStationRecord(gameState, &record)
        || record == nullptr)
    {
        return false;
    }

    *radiation = REPLAY_MAPPED_VALUE(RadiationLevel, mapHelper,
        decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated));
    const auto helperState = REPLAY_MAPPED_VALUE(ForgottenEngineState,
        progressionHelper,
        decltype(SDK::ACrForgottenEngineReplicationHelper::ForgottenEngineState));
    const bool active = nativeState == SDK::ECrMegamachineState::Active
        && helperState == nativeState;
    const bool exactStation = FE1Progression::IsCompletedStationRecord(world,
        *record);
    return active && exactStation && *radiation >= 0;
}

/** Retires only the authored inactive finale Mass owners and verifies pending requests. */
bool FE1Finale::RetireInactiveFinaleSpawnerWork(SDK::UWorld* world)
{
    if (world == nullptr || !GameplayAuthorityService::AllowsGameplayMutation(world))
    {
        return false;
    }

    std::vector<std::array<std::uint32_t, 4>> finaleGuids(
        FE1FinaleSpawnerCatalog::GuidWords().begin(),
        FE1FinaleSpawnerCatalog::GuidWords().end());
    auto spawners = FE1Progression::OrdinarySpawnerOperations();
    if (!spawners.RetireInactiveSpawnerBatch(world, finaleGuids))
    {
        LOG_ERROR("Replay: inactive finale Mass retirement failed, regeneration stopped");
        return false;
    }

    std::size_t pendingRequests = 0;
    if (!spawners.InspectPendingSpawnRequests(world, finaleGuids,
        &pendingRequests) || pendingRequests != 0)
    {
        LOG_ERROR("Replay: finale Mass retirement verification failed, pending requests = %llu",
            static_cast<unsigned long long>(pendingRequests));
        return false;
    }

    LOG_INFO("Replay: inactive finale Mass retirement verified identities = %llu, pendingRequests = 0",
        static_cast<unsigned long long>(finaleGuids.size()));
    return true;
}

/** Identifies the authored station by exact generated class and persistent GUID. */
bool FE1Finale::IsExactFinaleStation(const SDK::AActor* actor)
{
    if (actor == nullptr || actor->Class == nullptr
        || actor->Class->GetName() != "BP_EngineControlStation_Sequencer_C")
    {
        return false;
    }

    const auto* station = static_cast<const SDK::ACrMegamachineMainEngine*>(actor);
    return TimelineDeviceRegeneration::MatchesGuid(station->Guid,
        FE1DeviceTargets::ControlStation);
}

/** Publishes a fully verified regeneration once for its world and attempt. */
void FE1Finale::NotifyRegenerationSucceeded(SDK::UWorld* world)
{
    auto& state = FE1Facility::RuntimeState();
    const std::uint64_t loadIdentity = state.WorldLoadIdentity;
    const std::uint64_t attemptIdentity = state.RegenerationAttemptIdentity;
    if (world == nullptr || loadIdentity == 0 || attemptIdentity == 0
        || !state.ResetBatchApplied
        || !GameplayAuthorityService::AllowsGameplayMutation(world)
        || (_notifiedWorldLoadIdentity == loadIdentity
            && _notifiedRegenerationAttemptIdentity == attemptIdentity))
    {
        return;
    }

    if (CompletionPresentationNetwork::PublishSuccessfulRegeneration(world))
    {
        _notifiedWorldLoadIdentity = loadIdentity;
        _notifiedRegenerationAttemptIdentity = attemptIdentity;
    }
}

#ifdef _DEBUG
/** Installs native timeline hooks required by the Debug only finale combat option. */
bool FE1Finale::InitializeEventAlienSuppression(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Hooks == nullptr
        || self->hooks->Hooks->Install == nullptr || self->hooks->Hooks->Remove == nullptr
        || !NativeApi::IsReady() || NativeApi::Functions().TimelineEventOnPlay == nullptr
        || NativeApi::Functions().TimelineEventOnCompleted == nullptr)
    {
        return false;
    }

    _eventAlienSuppressionSelf = self;
    _originalTimelineEventOnPlay = nullptr;
    _originalTimelineEventOnCompleted = nullptr;
    _timelineEventOnPlayHook = self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(NativeApi::Functions().TimelineEventOnPlay),
        reinterpret_cast<void*>(&TimelineEventOnPlayDetour),
        reinterpret_cast<void**>(&_originalTimelineEventOnPlay));
    _timelineEventOnCompletedHook = self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(NativeApi::Functions().TimelineEventOnCompleted),
        reinterpret_cast<void*>(&TimelineEventOnCompletedDetour),
        reinterpret_cast<void**>(&_originalTimelineEventOnCompleted));
    if (_timelineEventOnPlayHook == nullptr || _originalTimelineEventOnPlay == nullptr
        || _timelineEventOnCompletedHook == nullptr
        || _originalTimelineEventOnCompleted == nullptr)
    {
        ShutdownEventAlienSuppression(self);
        LOG_ERROR("Replay: FE1 finale timeline hook installation failed");
        return false;
    }

    LOG_INFO("Replay: Debug finale combat option is ready for native wave timelines");
    return true;
}

/** Removes Debug timeline hooks before the shared native bindings are cleared. */
void FE1Finale::ShutdownEventAlienSuppression(IPluginSelf* self)
{
    IPluginSelf* hookOwner = _eventAlienSuppressionSelf != nullptr
        ? _eventAlienSuppressionSelf : self;
    if (hookOwner != nullptr && hookOwner->hooks != nullptr
        && hookOwner->hooks->Hooks != nullptr && hookOwner->hooks->Hooks->Remove != nullptr)
    {
        if (_timelineEventOnCompletedHook != nullptr)
        {
            hookOwner->hooks->Hooks->Remove(_timelineEventOnCompletedHook);
        }
        if (_timelineEventOnPlayHook != nullptr)
        {
            hookOwner->hooks->Hooks->Remove(_timelineEventOnPlayHook);
        }
    }
    _timelineEventOnCompletedHook = nullptr;
    _timelineEventOnPlayHook = nullptr;
    _originalTimelineEventOnCompleted = nullptr;
    _originalTimelineEventOnPlay = nullptr;
    _eventAlienSuppressionSelf = nullptr;
}

/** Matches only the authored FE1 wave timeline actor class used by all three waves. */
bool FE1Finale::IsFinaleWaveEvent(const SDK::ACrTimelineEvent* timelineEvent)
{
    return timelineEvent != nullptr && timelineEvent->Class != nullptr
        && timelineEvent->Class->GetName() == "BP_MainEngine_Event_WavE_1_C";
}

/** Temporarily selects Playing instead of Combat, then restores the authored property in place. */
void __fastcall FE1Finale::TimelineEventOnPlayDetour(
    SDK::ACrTimelineEvent* timelineEvent)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::TimelineEventOnPlayDetour);
    const SDK::ULevel* actorLevel = timelineEvent != nullptr ? timelineEvent->GetLevel() : nullptr;
    SDK::UWorld* world = actorLevel != nullptr
        ? (*NativeApi::Functions().Mapped.LevelOwningWorld.In(actorLevel)) : nullptr;
    bool* completionRequirement = NativeApi::Functions().Mapped
        .TimelineAllEnemiesMustBeDead.In(timelineEvent);
    const bool originalRequirement = completionRequirement != nullptr
        && *completionRequirement;
    const bool suppressCombat = _eventAlienSuppressionSelf != nullptr
        && IsFinaleWaveEvent(timelineEvent)
        && ReplayConfig::ReadDisableEventAliens(_eventAlienSuppressionSelf)
        && world != nullptr
        && GameplayAuthorityService::AllowsGameplayMutation(world)
        && originalRequirement;
    if (!suppressCombat)
    {
        REPLAY_PERF_FORWARD(replayPerformanceScope, _originalTimelineEventOnPlay(timelineEvent));
        return;
    }

    const std::string timelineName = timelineEvent->GetName();
    *completionRequirement = false;
    REPLAY_PERF_FORWARD(replayPerformanceScope, _originalTimelineEventOnPlay(timelineEvent));
    *completionRequirement = originalRequirement;
    LOG_INFO("Replay: finale wave combat suppressed by native timeline state: timeline = %s",
        timelineName.c_str());
}

/** Temporarily admits completion for a Replay selected Playing wave without retaining its actor. */
void __fastcall FE1Finale::TimelineEventOnCompletedDetour(
    SDK::ACrTimelineEvent* timelineEvent)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::TimelineEventOnCompletedDetour);
    const SDK::ULevel* actorLevel = timelineEvent != nullptr ? timelineEvent->GetLevel() : nullptr;
    SDK::UWorld* world = actorLevel != nullptr
        ? (*NativeApi::Functions().Mapped.LevelOwningWorld.In(actorLevel)) : nullptr;
    bool* completionRequirement = NativeApi::Functions().Mapped
        .TimelineAllEnemiesMustBeDead.In(timelineEvent);
    const SDK::ECrTimelineState state = timelineEvent != nullptr
        ? REPLAY_MAPPED_VALUE(TimelineCurrentState, timelineEvent, SDK::ECrTimelineState)
        : SDK::ECrTimelineState::Stopped;
    const bool originalRequirement = completionRequirement != nullptr
        && *completionRequirement;
    // OnPlay restores this value immediately, so Playing with the authored true value identifies the bypass.
    const bool temporarilyClearRequirement = IsFinaleWaveEvent(timelineEvent)
        && world != nullptr
        && GameplayAuthorityService::AllowsGameplayMutation(world)
        && state == SDK::ECrTimelineState::Playing
        && originalRequirement;
    const std::string timelineName = temporarilyClearRequirement
        ? timelineEvent->GetName() : std::string{};
    if (temporarilyClearRequirement)
    {
        *completionRequirement = false;
    }
    REPLAY_PERF_FORWARD(replayPerformanceScope, _originalTimelineEventOnCompleted(timelineEvent));
    if (temporarilyClearRequirement)
    {
        *completionRequirement = originalRequirement;
        LOG_INFO("Replay: finale wave combat requirement restored after native completion: timeline = %s",
            timelineName.c_str());
    }
}
#endif
}
