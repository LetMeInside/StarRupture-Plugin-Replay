/** Declares shared optional Client completion presentation and its native hook ownership. */
#pragma once

#include <cstdint>

#include "plugin_interface.h"

namespace SDK
{
    class UWorld;
}

#ifdef MODLOADER_CLIENT_BUILD
#include "Native/NativeApi.h"
namespace SDK
{
    class ACrMegamachineMainEngine;
    class ACrPlayerControllerBase;
    class FText;
    class UCrFlowSubsystem;
    class UCrFlowEventBase;
    class UCrPopupWindowFlowEvent;
    class UTexture2D;
}

namespace UC
{
    class FString;
}
#endif

namespace Replay
{
struct FacilityDefinition;
struct CompletionPresentationPolicy;

/** Intercepts the original native popup using registered policies and transient proof. */
class CompletionPresentation final
{
public:
#ifdef MODLOADER_CLIENT_BUILD
    /** Installs all provenance and popup hooks atomically from Replay's perspective. */
    static bool Initialize(IPluginSelf* self);

    /** Clears provenance and removes all presentation detours before DLL retirement. */
    static void Shutdown();

    /** Arms proof after the registered facility verifies its native finale preparation. */
    static void ArmReplayCompletion(const FacilityDefinition& facility, SDK::UWorld* world);

    /** Clears transient provenance only when its owning world is ending. */
    static void ClearWorld(SDK::UWorld* world);

    /** Invalidates replay provenance on native save-load resume. */
    static void ClearForSaveLoad();

private:
    /** Identifies the world and registered facility for one transient proof or candidate. */
    struct ReplayProof
    {
        SDK::UWorld* World = nullptr;
        const FacilityDefinition* Facility = nullptr;
    };

    /** Borrows one matching facility policy for a synchronous native popup call. */
    struct PopupExecutionContext
    {
        SDK::UWorld* World;
        const CompletionPresentationPolicy* Policy;
        bool IsReplayCompletion;
    };

    /** Finds the policy whose authored popup matches this native flow event. */
    static const FacilityDefinition* FindPopupFacility(const SDK::UCrFlowEventBase* event);

    /** Checks whether the active native flow contains a popup matching the candidate policy. */
    static bool CurrentFlowContainsPopup(const SDK::UCrFlowSubsystem* flow,
        const CompletionPresentationPolicy& policy);

    /** Removes one optional native detour while the ModLoader hook interface is live. */
    static void RemoveHook(HookHandle& hook);

    /** Builds one approved body and, for replay only, the replacement title. */
    static bool BuildReplacementText(const CompletionPresentationPolicy& policy, bool replayCompletion,
        const SDK::FText* nativeBody, SDK::FText* replacementTitle, SDK::FText* replacementBody);

    /** Calls the matched native FText::FromString overload without reflected class lookup. */
    static bool CreateNativeText(const wchar_t* text, SDK::FText* result);

    /** Appends policy text to the original body's current localized display string. */
    static bool AppendFirstCompletionParagraph(
        const SDK::FText* nativeBody, const wchar_t* paragraph, SDK::FText* replacementBody);

    /** Reads ITextData::GetDisplayString while the source FText owns its history. */
    static const UC::FString* GetLocalizedDisplayString(
        const SDK::FText* text);

    /** Releases an engine-created text history through the matched ITextData Release slot. */
    static void ReleaseNativeText(SDK::FText* text);

    /** Consumes a reset arm only for the exact station's native successful completion. */
    static void __fastcall MainEngineCompletedDetour(
        SDK::ACrMegamachineMainEngine* station);

    /** Records provenance only when native flow admission changes inactive to active. */
    static void __fastcall FlowExecuteDetour(
        SDK::UCrFlowSubsystem* flow, const UC::FString& flowName);

    /** Forwards native deactivation and discards any popup token left by an abandoned flow. */
    static void __fastcall FlowDeactivateDetour(SDK::UCrFlowSubsystem* flow);

    /** Establishes event-scoped popup context while preserving the original flow event. */
    static void __fastcall PopupExecuteDetour(
        SDK::UCrPopupWindowFlowEvent* event, SDK::UWorld* world);

    /** Replaces artwork for each matching facility popup and text only when replay provenance is known. */
    static void __fastcall ShowInfoPopupWindowDetour(
        SDK::ACrPlayerControllerBase* controller, SDK::UTexture2D* image,
        SDK::FText* title, SDK::FText* body, void* closeCallback);

    static IPluginSelf* _self;
    static HookHandle _mainEngineCompletedHook;
    static HookHandle _flowExecuteHook;
    static HookHandle _flowDeactivateHook;
    static HookHandle _popupExecuteHook;
    static HookHandle _showInfoPopupWindowHook;
    static NativeApi::MainEngineCompletedFunction _originalMainEngineCompleted;
    static NativeApi::FlowExecuteFunction _originalFlowExecute;
    static NativeApi::FlowDeactivateFunction _originalFlowDeactivate;
    static NativeApi::PopupExecuteFunction _originalPopupExecute;
    static NativeApi::ShowInfoPopupWindowFunction _originalShowInfoPopupWindow;
    static ReplayProof _armedReplay;
    static ReplayProof _pendingReplayFlow;
    static thread_local ReplayProof _completionCandidate;
    static thread_local PopupExecutionContext* _popupExecutionContext;
    static thread_local bool _insideShowReplacement;
#else
    /** Server builds have no presentation bindings or UI resources. */
    static bool Initialize(IPluginSelf*) { return false; }
    static void Shutdown() {}
    static void ArmReplayCompletion(const FacilityDefinition&, SDK::UWorld*) {}
    static void ClearWorld(SDK::UWorld*) {}
    static void ClearForSaveLoad() {}
#endif
};
}
