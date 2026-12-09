/** Declares shared optional Client completion presentation and its native hook ownership. */
#pragma once

#include <cstdint>
#include <string>

#include "plugin_interface.h"

namespace SDK
{
    class UWorld;
}

#ifdef MODLOADER_CLIENT_BUILD
#include "Native/NativeApi.h"
#include "Services/Presentation/CompletionPresentationPolicy.h"
namespace SDK
{
    class ACrMegamachineMainEngine;
    class ACrPlayerControllerBase;
    class FText;
    class UCrFlowSubsystem;
    class UCrFlowEventBase;
    class UCrPopupWindowFlowEvent;
    class UCrWaitFlowEvent;
    class UTexture2D;
    class UFunction;
    class UObject;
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

/** Intercepts the native completion flow using registered policies and transient proof. */
class CompletionPresentation final
{
public:
#ifdef MODLOADER_CLIENT_BUILD
    /** Installs all provenance and popup hooks atomically from Replay's perspective. */
    static bool Initialize(IPluginSelf* self);

    /** Clears provenance and removes all presentation detours before DLL retirement. */
    static void Shutdown();

    /** Clears transient provenance only when its owning world is ending. */
    static void ClearWorld(SDK::UWorld* world);

    /** Invalidates replay provenance on native save-load resume. */
    static void ClearForSaveLoad();

private:
    friend class GameplayCompletionService;
    /** Carries pre-forward native completion classification to its delayed popup. */
    struct CompletionProof
    {
        SDK::UWorld* World = nullptr;
        const FacilityDefinition* Facility = nullptr;
        CompletionMessageClassification Classification = CompletionMessageClassification::Unknown;
        bool CompletionAccepted = false;
        bool ReplayRewardGranted = false;
    };

    /** Borrows one matching facility policy for a synchronous native popup call. */
    struct PopupExecutionContext
    {
        SDK::UWorld* World;
        const CompletionPresentationPolicy* Policy;
        CompletionMessageClassification Classification;
        bool ReplayRewardGranted;
    };

    /** Finds the policy whose authored popup matches this native flow event. */
    static const FacilityDefinition* FindPopupFacility(const SDK::UCrFlowEventBase* event);

    /** Checks whether the active native flow contains a popup matching the candidate policy. */
    static bool CurrentFlowContainsPopup(const SDK::UCrFlowSubsystem* flow,
        const CompletionPresentationPolicy& policy);

    /** Retains the exact authored 58-second event for a proven subsequent FE1 flow. */
    static void ArmReplayWaitBypass(SDK::UCrFlowSubsystem* flow,
        const CompletionProof& candidate);

    /** Clears the transient event identity when its flow is retired or advances to the popup. */
    static void ClearReplayWaitBypass(SDK::UCrFlowSubsystem* flow);

    /** Confirms native local completion before allowing replay timing or reward presentation. */
    static void ConfirmLocalCompletion(SDK::UWorld* world, const FacilityDefinition* facility,
        bool accepted, bool replayRewardGranted);

    /** Removes one required native detour while the ModLoader hook interface is live. */
    static void RemoveHook(HookHandle& hook);

    /** Retires presentation hooks and the retained texture before engine allocator shutdown. */
    static void EngineShutdownCallback();

    /** Builds approved text only when pre-forward native state classified the playthrough. */
    static bool BuildReplacementText(const CompletionPresentationPolicy& policy,
        CompletionMessageClassification classification,
        bool replayRewardGranted,
        const SDK::FText* nativeBody, SDK::FText* replacementTitle, SDK::FText* replacementBody);

    /** Creates native FText from UTF-16 and verifies the complete display string before forwarding. */
    static bool CreateNativeText(const wchar_t* text, SDK::FText* result);

    /** Appends policy text to the original body's current localized display string. */
    static bool AppendFirstCompletionParagraph(
        const SDK::FText* nativeBody, const wchar_t* paragraph, SDK::FText* replacementBody);

    /** Converts an owned FText to its localized display string and frees the engine FString buffer. */
    static bool GetLocalizedDisplayString(const SDK::FText* text, std::wstring& displayString);

    /** Releases an engine-created text history through the matched ITextData Release slot. */
    static void ReleaseNativeText(SDK::FText* text);

    /** Resolves resident Kismet text functions through ModLoader's hash based object lookup. */
    static void ResolveTextLibrary();

    /** Records provenance only when native flow admission changes inactive to active. */
    static void __fastcall FlowExecuteDetour(
        SDK::UCrFlowSubsystem* flow, const UC::FString& flowName);

    /** Forwards native deactivation and discards any popup token left by an abandoned flow. */
    static void __fastcall FlowDeactivateDetour(SDK::UCrFlowSubsystem* flow);

    /** Establishes event-scoped popup context while preserving the original flow event. */
    static void __fastcall PopupExecuteDetour(
        SDK::UCrPopupWindowFlowEvent* event, SDK::UWorld* world, bool executionFlag);

    /** Completes only the current authored replay wait before native timer creation. */
    static void __fastcall WaitFlowEventExecuteDetour(
        SDK::UCrWaitFlowEvent* event, SDK::UWorld* world, bool executionFlag);

    /** Substitutes artwork and selects replay text or augments the localized native text. */
    static void __fastcall ShowInfoPopupWindowDetour(
        SDK::ACrPlayerControllerBase* controller, SDK::UTexture2D* image,
        SDK::FText* title, SDK::FText* body, void* closeCallback);

    static IPluginSelf* _self;
    static HookHandle _flowExecuteHook;
    static HookHandle _flowDeactivateHook;
    static HookHandle _popupExecuteHook;
    static HookHandle _waitFlowEventExecuteHook;
    static HookHandle _showInfoPopupWindowHook;
    static NativeApi::FlowExecuteFunction _originalFlowExecute;
    static NativeApi::FlowDeactivateFunction _originalFlowDeactivate;
    static NativeApi::PopupExecuteFunction _originalPopupExecute;
    static NativeApi::WaitFlowEventExecuteFunction _originalWaitFlowEventExecute;
    static NativeApi::ShowInfoPopupWindowFunction _originalShowInfoPopupWindow;
    static CompletionProof _pendingCompletionFlow;
    static SDK::UCrFlowSubsystem* _replayWaitFlow;
    static SDK::UCrFlowSubsystem* _pendingCompletionFlowSubsystem;
    static SDK::UCrWaitFlowEvent* _replayWaitEvent;
    static SDK::UWorld* _replayWaitWorld;
    static thread_local CompletionProof _completionCandidate;
    static thread_local PopupExecutionContext* _popupExecutionContext;
    static thread_local bool _insideShowReplacement;
    static bool _engineShutdownCallbackRegistered;
    static bool _engineShutdownStarted;
    static SDK::UObject* _textLibraryDefaultObject;
    static SDK::UFunction* _stringToTextFunction;
    static SDK::UFunction* _textToStringFunction;
#else
    /** Server builds have no presentation bindings or UI resources. */
    static bool Initialize(IPluginSelf*) { return false; }
    static void Shutdown() {}
    static void ClearWorld(SDK::UWorld*) {}
    static void ClearForSaveLoad() {}
#endif
};
}
