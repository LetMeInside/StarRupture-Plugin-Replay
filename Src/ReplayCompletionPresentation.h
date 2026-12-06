/**
 * Owns optional Client interception of the native FE1 completion popup.
 * It forwards native flow and close behavior, independently substituting
 * artwork and policy-approved text after exact popup/provenance checks.
 * Replay provenance contains world/flow state only and retains no station.
 */
#pragma once

#include <cstdint>

#include "plugin_interface.h"

namespace SDK
{
    class UWorld;
}

#ifdef MODLOADER_CLIENT_BUILD
#include <vector>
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

/**
 * Intercepts only the original FE1 completion popup on Client builds.
 * Replay provenance is transient, bound to one world and one admitted flow.
 */
class ReplayCompletionPresentation final
{
public:
#ifdef MODLOADER_CLIENT_BUILD
    /** Resolves optional popup hooks without affecting core plugin readiness. */
    static bool ResolveNativeBindings(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Installs optional hooks; failure leaves the native popup unchanged. */
    static bool Initialize(IPluginSelf* self);

    /** Removes hooks and clears world-bound presentation provenance. */
    static void Shutdown();

    /** Arms one successful replay completion after resident finale rearm. */
    static void ArmReplayCompletion(SDK::UWorld* world);

    /** Clears transient provenance when a save is loaded or its world ends. */
    static void ClearWorld(SDK::UWorld* world);

    /** Clears provenance without requiring a world pointer at save-load time. */
    static void ClearForSaveLoad();

private:
    using MainEngineCompletedFunction = void(__fastcall*)(SDK::ACrMegamachineMainEngine*);
    using FlowExecuteFunction = void(__fastcall*)(SDK::UCrFlowSubsystem*, const UC::FString&);
    using FlowDeactivateFunction = void(__fastcall*)(SDK::UCrFlowSubsystem*);
    using PopupExecuteFunction = void(__fastcall*)(SDK::UCrPopupWindowFlowEvent*, SDK::UWorld*);
    using ShowInfoPopupWindowFunction = void(__fastcall*)(SDK::ACrPlayerControllerBase*,
        SDK::UTexture2D*, SDK::FText*, SDK::FText*, void*);
    using FTextFromWideStringFunction = SDK::FText*(__fastcall*)(SDK::FText*, const wchar_t*);

    /** Carries one exact popup event's world and proven replay branch synchronously. */
    struct PopupExecutionContext
    {
        SDK::UWorld* World = nullptr;
        bool IsReplayCompletion = false;
    };

    /** Validates the exact cooked popup event and its outer flow asset. */
    static bool IsExactForgottenEnginePopup(const SDK::UCrFlowEventBase* event);

    /** Confirms the accepted current native flow contains the exact popup. */
    static bool CurrentFlowContainsForgottenEnginePopup(const SDK::UCrFlowSubsystem* flow);

    /** Builds engine-owned FText objects for one approved presentation branch. */
    static bool BuildReplacementText(bool replayCompletion, const SDK::FText* nativeBody,
        SDK::FText* replacementTitle, SDK::FText* replacementBody);

    /** Decodes the embedded Client artwork once and publishes its cached native texture. */
    static SDK::UTexture2D* GetArtworkTexture();

    /** Resolves optional engine texture and strong-reference functions without gating text hooks. */
    static void ResolveArtworkBindings(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Finds one verified presentation fingerprint without making it a loader-required binding. */
    static std::uintptr_t ResolveOptionalPresentationAddress(IPluginSelf* self,
        IPluginHookScanner* scanner, const char* key, const char* pattern);

    /** Reads and aspect-pads the embedded PNG into BGRA8 pixels for native texture creation. */
    static bool DecodeArtworkPixels(std::vector<std::uint8_t>& pixels);

    /** Copies the Client RCDATA PNG into owned memory before WIC creates its stream. */
    static bool LoadEmbeddedArtworkBytes(std::vector<std::uint8_t>& encodedPng);

    /** Creates the WIC stream/decoder from an owned resource copy. */
    static bool DecodeArtworkStream(void* factory, const std::vector<std::uint8_t>& encodedPng,
        std::vector<std::uint8_t>& pixels);

    /** Decodes the WIC frame through opaque pointers to keep Windows imaging types out of the header. */
    static bool DecodeArtworkFrame(void* factory, void* decoder,
        std::vector<std::uint8_t>& pixels);

    /** Places the source BGRA image without resampling in the transparent ratio canvas. */
    static bool PadArtworkPixels(const std::vector<std::uint8_t>& sourcePixels,
        std::vector<std::uint8_t>& pixels);

    /** Creates the native one-mip transient texture and synchronously copies the supplied CPU pixels. */
    static SDK::UTexture2D* CreateArtworkTexture(const std::vector<std::uint8_t>& pixels);

    /** Retains the cached UTexture2D through UE's strong UObject reference path. */
    static bool RetainArtworkTexture(SDK::UTexture2D* texture);

    /** Releases Replay's strong texture reference while any popup brush keeps its own reference. */
    static void ReleaseArtworkTexture();

    /** Constructs one native FText through the matched UE FText function. */
    static bool CreateNativeText(const wchar_t* text, SDK::FText* result);

    /** Appends the approved paragraph to the native body's localized display string. */
    static bool AppendFirstCompletionParagraph(const SDK::FText* nativeBody,
        SDK::FText* replacementBody);

    /** Reads the localized display FString through the matched UE ITextData vtable. */
    static const UC::FString* GetLocalizedDisplayString(const SDK::FText* text);

    /** Releases one FText reference using the matched native text-data vtable. */
    static void ReleaseNativeText(SDK::FText* text);

    /** Removes one installed presentation detour through ModLoader's hook owner. */
    static void RemoveHook(HookHandle& hook);

    /** Forwards local finale completion while scoping the replay candidate. */
    static void __fastcall MainEngineCompletedDetour(SDK::ACrMegamachineMainEngine* station);

    /** Records replay provenance only after native flow admission succeeds. */
    static void __fastcall FlowExecuteDetour(SDK::UCrFlowSubsystem* flow,
        const UC::FString& flowName);

    /** Clears an unconsumed replay token when native flow execution ends. */
    static void __fastcall FlowDeactivateDetour(SDK::UCrFlowSubsystem* flow);

    /** Scopes exact popup execution without changing the authored event. */
    static void __fastcall PopupExecuteDetour(SDK::UCrPopupWindowFlowEvent* event,
        SDK::UWorld* world);

    /** Replaces only FE1 popup text and forwards its image and native close callback. */
    static void __fastcall ShowInfoPopupWindowDetour(SDK::ACrPlayerControllerBase* controller,
        SDK::UTexture2D* image, SDK::FText* title, SDK::FText* body, void* closeCallback);

    static IPluginSelf* _self;
    static HookHandle _mainEngineCompletedHook;
    static HookHandle _flowExecuteHook;
    static HookHandle _flowDeactivateHook;
    static HookHandle _popupExecuteHook;
    static HookHandle _showInfoPopupWindowHook;
    static MainEngineCompletedFunction _originalMainEngineCompleted;
    static FlowExecuteFunction _originalFlowExecute;
    static FlowDeactivateFunction _originalFlowDeactivate;
    static PopupExecuteFunction _originalPopupExecute;
    static ShowInfoPopupWindowFunction _originalShowInfoPopupWindow;
    static FTextFromWideStringFunction _textFromWideString;
    static std::uintptr_t _mainEngineCompletedAddress;
    static std::uintptr_t _flowExecuteAddress;
    static std::uintptr_t _flowDeactivateAddress;
    static std::uintptr_t _popupExecuteAddress;
    static std::uintptr_t _showInfoPopupWindowAddress;
    static std::uintptr_t _textFromWideStringAddress;
    static std::uintptr_t _textureCreateTransientAddress;
    static std::uintptr_t _retainObjectAddress;
    static std::uintptr_t _releaseObjectAddress;
    static SDK::UTexture2D* _artworkTexture;
    static bool _artworkInitializationAttempted;
    static SDK::UWorld* _armedReplayWorld;
    static SDK::UWorld* _pendingReplayFlowWorld;
    static thread_local SDK::UWorld* _completionCandidateWorld;
    static thread_local PopupExecutionContext* _popupExecutionContext;
    static thread_local bool _insideShowReplacement;
#else
    /** Server builds have no presentation bindings or UI resources. */
    static bool ResolveNativeBindings(IPluginSelf*, IPluginHookScanner*) { return false; }
    static bool Initialize(IPluginSelf*) { return false; }
    static void Shutdown() {}
    static void ArmReplayCompletion(SDK::UWorld*) {}
    static void ClearWorld(SDK::UWorld*) {}
    static void ClearForSaveLoad() {}
#endif
};
