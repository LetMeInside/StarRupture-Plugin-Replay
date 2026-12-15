/** Owns authoritative completion provenance and the shared native flow timing hooks. */
#pragma once

#include "Facilities/FacilityDefinition.h"
#include "plugin_interface.h"
#include "Native/NativeApi.h"
namespace SDK
{
    class ACrMegamachineMainEngine;
    class UCrFlowEventBase;
    class UCrFlowSubsystem;
    class UCrWaitFlowEvent;
    class UWorld;
}

namespace UC
{
    class FString;
}

namespace Replay
{
    /** Installs and retires the shared forwarding boundary for local station completion. */
    class GameplayCompletionService final
    {
    public:
        /** Installs the shared native station-completion hook. */
        static bool Initialize(IPluginSelf* self);

        /** Installs required common flow hooks after occupancy sampling is ready. */
        static bool InitializeFlowHooks(IPluginSelf* self);

        /** Removes every shared native hook before its callback code can be retired. */
        static void Shutdown();

        /** Clears flow provenance only when its owning world is ending. */
        static void ClearWorld(SDK::UWorld* world);

        /** Invalidates flow provenance when a native save-load resumes. */
        static void ClearForSaveLoad();

    private:
        /** Carries the completion transaction across native flow and completion calls. */
        struct CompletionProof
        {
            SDK::UWorld* World = nullptr;
            const FacilityDefinition* Facility = nullptr;
            CompletionMessageClassification Classification = CompletionMessageClassification::Unknown;
            bool CompletionAccepted = false;
        };

        /** Forwards native completion and publishes its accepted result to shared flow handling. */
        static void __fastcall OnCompletedDetour(SDK::ACrMegamachineMainEngine* station);

        /** Tracks only the authored completion flow activated by the current completion transaction. */
        static void __fastcall FlowExecuteDetour(
            SDK::UCrFlowSubsystem* flow, const UC::FString& flowName);

        /** Retires flow proof and wait identity after native deactivation. */
        static void __fastcall FlowDeactivateDetour(SDK::UCrFlowSubsystem* flow);

        /** Completes only the exact accepted subsequent-playthrough wait. */
        static void __fastcall WaitFlowEventExecuteDetour(
            SDK::UCrWaitFlowEvent* event, SDK::UWorld* world, bool executionFlag);

        /** Checks the current native flow array for the exact authored popup. */
        static bool CurrentFlowContainsPopup(const SDK::UCrFlowSubsystem* flow,
            const CompletionFlowPolicy& policy);

        /** Arms the exact 58-second event after authoritative completion acceptance. */
        static void ConfirmLocalCompletion(SDK::UWorld* world,
            const FacilityDefinition* facility, bool accepted);

        /** Retains only the event at index three followed by the exact authored popup. */
        static void ArmReplayWaitBypass(SDK::UCrFlowSubsystem* flow,
            const CompletionProof& proof);

        /** Clears the retained wait only for its owning flow or lifecycle retirement. */
        static void ClearReplayWaitBypass(SDK::UCrFlowSubsystem* flow);

        /** Removes one detour while the borrowed ModLoader hook interface remains valid. */
        static void RemoveHook(HookHandle& hook);

        /** Retires common completion hooks before the engine allocator shuts down. */
        static void EngineShutdownCallback();

        static IPluginSelf* _self;
        static HookHandle _hook;
        static NativeApi::MainEngineCompletedFunction _original;
        static HookHandle _flowExecuteHook;
        static HookHandle _flowDeactivateHook;
        static HookHandle _waitFlowEventExecuteHook;
        static NativeApi::FlowExecuteFunction _originalFlowExecute;
        static NativeApi::FlowDeactivateFunction _originalFlowDeactivate;
        static NativeApi::WaitFlowEventExecuteFunction _originalWaitFlowEventExecute;
        static CompletionProof _pendingCompletionFlow;
        static SDK::UCrFlowSubsystem* _replayWaitFlow;
        static SDK::UCrFlowSubsystem* _pendingCompletionFlowSubsystem;
        static SDK::UCrWaitFlowEvent* _replayWaitEvent;
        static SDK::UWorld* _replayWaitWorld;
        static thread_local CompletionProof _completionCandidate;
        static bool _engineShutdownCallbackRegistered;
        static bool _engineShutdownStarted;
    };
}
