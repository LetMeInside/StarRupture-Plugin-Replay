/** Owns authoritative completion and its qualified native flow timing hooks. */
#include "GameplayCompletionService.h"
#include "Services/Diagnostics/DebugPerformanceInstrumentation.h"

#include "Facilities/FacilityRegistry.h"
#include "Native/NativeApi.h"
#include "Config/Config.h"
#include "Services/Facility/CompletionWaitPolicy.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/GameplayAuthorityService.h"
#include "Services/Presentation/CompletionPresentationNetwork.h"
#include "plugin_helpers.h"

#include <string>
#include <type_traits>

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Engine_classes.hpp"
#include "Chimera_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))

namespace Replay
{
IPluginSelf* GameplayCompletionService::_self = nullptr;
HookHandle GameplayCompletionService::_hook = nullptr;
NativeApi::MainEngineCompletedFunction GameplayCompletionService::_original = nullptr;
HookHandle GameplayCompletionService::_flowExecuteHook = nullptr;
HookHandle GameplayCompletionService::_flowDeactivateHook = nullptr;
HookHandle GameplayCompletionService::_waitFlowEventExecuteHook = nullptr;
NativeApi::FlowExecuteFunction GameplayCompletionService::_originalFlowExecute = nullptr;
NativeApi::FlowDeactivateFunction GameplayCompletionService::_originalFlowDeactivate = nullptr;
NativeApi::WaitFlowEventExecuteFunction GameplayCompletionService::_originalWaitFlowEventExecute = nullptr;
GameplayCompletionService::CompletionProof GameplayCompletionService::_pendingCompletionFlow{};
SDK::UCrFlowSubsystem* GameplayCompletionService::_replayWaitFlow = nullptr;
SDK::UCrFlowSubsystem* GameplayCompletionService::_pendingCompletionFlowSubsystem = nullptr;
SDK::UCrWaitFlowEvent* GameplayCompletionService::_replayWaitEvent = nullptr;
SDK::UWorld* GameplayCompletionService::_replayWaitWorld = nullptr;
thread_local GameplayCompletionService::CompletionProof GameplayCompletionService::_completionCandidate{};
bool GameplayCompletionService::_engineShutdownCallbackRegistered = false;
bool GameplayCompletionService::_engineShutdownStarted = false;

/** Installs the shared station-completion hook. */
bool GameplayCompletionService::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Hooks == nullptr
        || self->hooks->Hooks->Install == nullptr || self->hooks->Hooks->Remove == nullptr)
    {
        return false;
    }

    _self = self;
    _hook = self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(NativeApi::Functions().MainEngineCompleted),
        reinterpret_cast<void*>(&OnCompletedDetour), reinterpret_cast<void**>(&_original));
    if (_hook == nullptr || _original == nullptr)
    {
        Shutdown();
        return false;
    }
    LOG_INFO("Replay: shared gameplay completion hook installed");
    return true;
}

/** Installs qualified flow hooks at the existing post-occupancy initialization boundary. */
bool GameplayCompletionService::InitializeFlowHooks(IPluginSelf* self)
{
    if (self == nullptr || self != _self || self->hooks == nullptr
        || self->hooks->Hooks == nullptr || self->hooks->Hooks->Install == nullptr
        || self->hooks->Hooks->Remove == nullptr || self->hooks->Engine == nullptr
        || self->hooks->Engine->RegisterOnShutdown == nullptr
        || self->hooks->Engine->UnregisterOnShutdown == nullptr
        || _hook == nullptr || _original == nullptr)
    {
        return false;
    }
    _flowExecuteHook = self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(NativeApi::Functions().FlowExecute),
        reinterpret_cast<void*>(&FlowExecuteDetour), reinterpret_cast<void**>(&_originalFlowExecute));
    _flowDeactivateHook = self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(NativeApi::Functions().FlowDeactivate),
        reinterpret_cast<void*>(&FlowDeactivateDetour), reinterpret_cast<void**>(&_originalFlowDeactivate));
    _waitFlowEventExecuteHook = self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(NativeApi::Functions().WaitFlowEventExecute),
        reinterpret_cast<void*>(&WaitFlowEventExecuteDetour),
        reinterpret_cast<void**>(&_originalWaitFlowEventExecute));
    if (_hook == nullptr || _original == nullptr || _flowExecuteHook == nullptr
        || _originalFlowExecute == nullptr || _flowDeactivateHook == nullptr
        || _originalFlowDeactivate == nullptr || _waitFlowEventExecuteHook == nullptr
        || _originalWaitFlowEventExecute == nullptr)
    {
        Shutdown();
        return false;
    }

    _engineShutdownStarted = false;
    self->hooks->Engine->RegisterOnShutdown(&EngineShutdownCallback);
    _engineShutdownCallbackRegistered = true;
    LOG_INFO("Replay: shared completion flow hooks installed");
    return true;
}

/** Removes every native hook before clearing retained flow and completion state. */
void GameplayCompletionService::Shutdown()
{
    if (_engineShutdownCallbackRegistered)
    {
        if (!_engineShutdownStarted && _self != nullptr && _self->hooks != nullptr
            && _self->hooks->Engine != nullptr
            && _self->hooks->Engine->UnregisterOnShutdown != nullptr)
        {
            _self->hooks->Engine->UnregisterOnShutdown(&EngineShutdownCallback);
        }
        _engineShutdownCallbackRegistered = false;
    }
    RemoveHook(_waitFlowEventExecuteHook);
    RemoveHook(_flowDeactivateHook);
    RemoveHook(_flowExecuteHook);
    RemoveHook(_hook);
    _original = nullptr;
    _originalFlowExecute = nullptr;
    _originalFlowDeactivate = nullptr;
    _originalWaitFlowEventExecute = nullptr;
    _pendingCompletionFlow = {};
    _pendingCompletionFlowSubsystem = nullptr;
    ClearReplayWaitBypass(nullptr);
    _completionCandidate = {};
    _self = nullptr;
}

/** Marks engine shutdown before removing hooks that may access native engine state. */
void GameplayCompletionService::EngineShutdownCallback()
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::GameplayCompletionEngineShutdown);
    _engineShutdownStarted = true;
    Shutdown();
}

/** Removes one detour while the borrowed ModLoader hook interface remains valid. */
void GameplayCompletionService::RemoveHook(HookHandle& hook)
{
    if (hook != nullptr && _self != nullptr && _self->hooks != nullptr
        && _self->hooks->Hooks != nullptr && _self->hooks->Hooks->Remove != nullptr)
    {
        _self->hooks->Hooks->Remove(hook);
    }
    hook = nullptr;
}

/** Preserves completion provenance around the native call and publishes its authoritative result. */
void __fastcall GameplayCompletionService::OnCompletedDetour(
    SDK::ACrMegamachineMainEngine* station)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::OnCompletedDetour);
    const bool replayEnabled = ReplayConfig::IsEnabled();
    const SDK::ULevel* level = station != nullptr ? station->GetLevel() : nullptr;
    SDK::UWorld* world = level != nullptr ? (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) : nullptr;
    CompletionProof previous = _completionCandidate;
    CompletionProof candidate{};
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        if (facility->MatchesCompletionStation != nullptr
            && facility->MatchesCompletionStation(station)
            && facility->OnLocalCompletionBeginning != nullptr)
        {
            candidate.World = world;
            candidate.Facility = facility;
            candidate.Classification = facility->OnLocalCompletionBeginning(station);
            break;
        }
    }

    if (candidate.Facility != nullptr && candidate.Facility->Id == FacilityId::FE1
        && IsQualifiedPlaythroughClassification(candidate.Classification)
        && GameplayAuthorityService::AllowsGameplayMutation(world))
    {
        CompletionPresentationNetwork::SetAuthoritativeClassification(world,
            candidate.Classification);
    }

    _completionCandidate = replayEnabled ? candidate : CompletionProof{};
    REPLAY_PERF_FORWARD(replayPerformanceScope, _original(station));
    _completionCandidate = previous;
    if (!GameplayAuthorityService::AllowsGameplayMutation(world))
    {
        return;
    }

    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        if (facility->MatchesCompletionStation == nullptr
            || !facility->MatchesCompletionStation(station) || facility->OnLocalCompletion == nullptr)
        {
            continue;
        }

        const bool accepted = facility->OnLocalCompletion(station,
            replayEnabled ? candidate.Classification : CompletionMessageClassification::Unknown);
        ConfirmLocalCompletion(world, facility, accepted);
    }
}

/** Tracks only the exact completion flow started by the synchronous native call. */
void __fastcall GameplayCompletionService::FlowExecuteDetour(
    SDK::UCrFlowSubsystem* flow, const UC::FString& flowName)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::FlowExecuteDetour);
    const CompletionProof candidate = _completionCandidate;
    const CompletionFlowPolicy* policy = candidate.Facility != nullptr
        ? candidate.Facility->CompletionFlow : nullptr;
    if (flow == nullptr || policy == nullptr || policy->FlowName == nullptr)
    {
        REPLAY_PERF_FORWARD(replayPerformanceScope, _originalFlowExecute(flow, flowName));
        return;
    }

    bool targetFlow = false;
    try
    {
        targetFlow = flowName.ToWString() == policy->FlowName;
    }
    catch (...)
    {
        targetFlow = false;
    }
    const bool wasActive = REPLAY_MAPPED_VALUE(FlowActive, flow, bool);
    const bool candidateIsCurrent = candidate.World != nullptr
        && candidate.World == FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf());
    if (candidateIsCurrent && targetFlow && _pendingCompletionFlow.World == candidate.World
        && _pendingCompletionFlow.Facility == candidate.Facility)
    {
        _pendingCompletionFlow = {};
    }

    REPLAY_PERF_FORWARD(replayPerformanceScope, _originalFlowExecute(flow, flowName));
    if (!targetFlow)
    {
        return;
    }

    const bool isActive = REPLAY_MAPPED_VALUE(FlowActive, flow, bool);
    const bool accepted = candidateIsCurrent && !wasActive && isActive;
    const bool popupMatched = accepted && CurrentFlowContainsPopup(flow, *policy);
    LOG_INFO("Replay: completion flow accepted = %s, authoredPopup = %s, classification = %u",
        accepted ? "yes" : "no", popupMatched ? "yes" : "no",
        static_cast<unsigned int>(candidate.Classification));
    if (popupMatched)
    {
        _pendingCompletionFlow = candidate;
        _pendingCompletionFlowSubsystem = flow;
    }
}

/** Forwards native deactivation and discards proof retained by its flow. */
void __fastcall GameplayCompletionService::FlowDeactivateDetour(SDK::UCrFlowSubsystem* flow)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::FlowDeactivateDetour);
    REPLAY_PERF_FORWARD(replayPerformanceScope, _originalFlowDeactivate(flow));
    ClearReplayWaitBypass(flow);
    if (flow == _pendingCompletionFlowSubsystem)
    {
        _pendingCompletionFlowSubsystem = nullptr;
    }
    const SDK::UWorld* currentWorld = FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf());
    if (currentWorld == _pendingCompletionFlow.World)
    {
        _pendingCompletionFlow = {};
    }
}

/** Checks whether the active native flow contains its exact authored popup. */
bool GameplayCompletionService::CurrentFlowContainsPopup(
    const SDK::UCrFlowSubsystem* flow, const CompletionFlowPolicy& policy)
{
    if (flow == nullptr || policy.MatchesPopup == nullptr)
    {
        return false;
    }
    auto& currentFlow = REPLAY_MAPPED_VALUE(FlowCurrent, flow,
        decltype(SDK::UCrFlowSubsystem::CurrentFlow));
    const auto& events = REPLAY_MAPPED_VALUE(FlowEvents, &currentFlow,
        decltype(SDK::FCrFlowEventCombinedData::FlowEvents));
    for (int32_t index = 0; index < events.Num(); ++index)
    {
        if (policy.MatchesPopup(events[index]))
        {
            return true;
        }
    }
    return false;
}

/** Publishes accepted completion and arms the repeat-only wait bypass. */
void GameplayCompletionService::ConfirmLocalCompletion(SDK::UWorld* world,
    const FacilityDefinition* facility, bool accepted)
{
    if (world == nullptr || facility == nullptr || _pendingCompletionFlow.World != world
        || _pendingCompletionFlow.Facility != facility)
    {
        return;
    }
    _pendingCompletionFlow.CompletionAccepted = accepted;
    if (accepted)
    {
        ArmReplayWaitBypass(_pendingCompletionFlowSubsystem, _pendingCompletionFlow);
    }
}

/** Retains index three only when the exact subsequent FE1 popup follows at index four. */
void GameplayCompletionService::ArmReplayWaitBypass(
    SDK::UCrFlowSubsystem* flow, const CompletionProof& proof)
{
    if (flow == nullptr || proof.Classification != CompletionMessageClassification::SubsequentPlaythrough
        || !proof.CompletionAccepted || proof.Facility == nullptr
        || proof.Facility->CompletionFlow == nullptr || proof.World == nullptr)
    {
        return;
    }
    auto& currentFlow = REPLAY_MAPPED_VALUE(FlowCurrent, flow,
        decltype(SDK::UCrFlowSubsystem::CurrentFlow));
    const auto& events = REPLAY_MAPPED_VALUE(FlowEvents, &currentFlow,
        decltype(SDK::FCrFlowEventCombinedData::FlowEvents));
    if (events.Num() <= 4)
    {
        return;
    }
    auto* wait = static_cast<SDK::UCrWaitFlowEvent*>(events[3]);
    const float waitTime = wait != nullptr
        ? REPLAY_MAPPED_VALUE(WaitTime, wait, decltype(SDK::UCrWaitFlowEvent::Time)) : -1.0f;
    const auto& policy = *proof.Facility->CompletionFlow;
    if (wait == nullptr || wait->Class == nullptr
        || wait->Class->GetName() != "CrWaitFlowEvent" || waitTime != 58.0f
        || policy.MatchesPopup == nullptr || !policy.MatchesPopup(events[4]))
    {
        return;
    }
    _replayWaitFlow = flow;
    _replayWaitEvent = wait;
    _replayWaitWorld = proof.World;
    LOG_INFO("Replay: subsequent FE1 flow armed native 58-second wait bypass");
}

/** Clears the retained wait only for its owning flow or a full lifecycle retirement. */
void GameplayCompletionService::ClearReplayWaitBypass(SDK::UCrFlowSubsystem* flow)
{
    if (flow != nullptr && flow != _replayWaitFlow)
    {
        return;
    }
    _replayWaitFlow = nullptr;
    _replayWaitEvent = nullptr;
    _replayWaitWorld = nullptr;
}

/** Clears transient completion and wait state owned by the ending world. */
void GameplayCompletionService::ClearWorld(SDK::UWorld* world)
{
    if (world == nullptr || world == _pendingCompletionFlow.World)
    {
        _pendingCompletionFlow = {};
        _pendingCompletionFlowSubsystem = nullptr;
    }
    if (world == nullptr || world == _replayWaitWorld)
    {
        ClearReplayWaitBypass(nullptr);
    }
    if (world == nullptr || world == _completionCandidate.World)
    {
        _completionCandidate = {};
    }
}

/** Clears transient flow state at the native save-load boundary. */
void GameplayCompletionService::ClearForSaveLoad()
{
    _pendingCompletionFlow = {};
    _pendingCompletionFlowSubsystem = nullptr;
    ClearReplayWaitBypass(nullptr);
    _completionCandidate = {};
}

/** Completes the exact accepted repeat wait before native timer creation. */
void __fastcall GameplayCompletionService::WaitFlowEventExecuteDetour(
    SDK::UCrWaitFlowEvent* event, SDK::UWorld* world, bool executionFlag)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::WaitFlowEventExecuteDetour);
    const auto* currentEvent = _replayWaitFlow != nullptr
        ? REPLAY_MAPPED_VALUE(FlowCurrentEvent, _replayWaitFlow,
            decltype(SDK::UCrFlowSubsystem::CurrentFlowEvent)) : nullptr;
    const auto* currentIndex = _replayWaitFlow != nullptr
        ? &REPLAY_MAPPED_VALUE(FlowCurrentEventIndex, _replayWaitFlow, std::int32_t) : nullptr;
    const auto* active = _replayWaitFlow != nullptr
        ? &REPLAY_MAPPED_VALUE(FlowActive, _replayWaitFlow, bool) : nullptr;
    const bool exactReplayWait = event != nullptr && event == _replayWaitEvent
        && world == _replayWaitWorld && world != nullptr
        && world == FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        && currentEvent == event && currentIndex != nullptr && *currentIndex == 3
        && active != nullptr && *active && _pendingCompletionFlow.World == world
        && _pendingCompletionFlow.CompletionAccepted
        && _pendingCompletionFlow.Classification
            == CompletionMessageClassification::SubsequentPlaythrough;
    const bool standaloneWorld = GameplayAuthorityService::ReadMode(world)
        == GameplayAuthorityMode::Standalone;
    const bool bypassWait = CompletionWaitPolicy::ShouldBypassRepeatWait(
        exactReplayWait, _pendingCompletionFlow.CompletionAccepted,
        _pendingCompletionFlow.Classification, standaloneWorld);
    if (!bypassWait)
    {
        REPLAY_PERF_FORWARD(replayPerformanceScope,
            _originalWaitFlowEventExecute(event, world, executionFlag));
        return;
    }
    REPLAY_MAPPED_VALUE(WaitWorld, event, decltype(SDK::UCrWaitFlowEvent::World)) = world;
    _replayWaitEvent = nullptr;
    event->Complete();
#ifdef _DEBUG
    LOG_INFO("Replay: native completion wait Complete call returned at event index = 3");
#endif
}
}
