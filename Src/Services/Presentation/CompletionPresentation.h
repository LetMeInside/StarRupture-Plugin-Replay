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
    class UCrFlowEventBase;
    class UCrPopupWindowFlowEvent;
    class UTexture2D;
    class UFunction;
    class UObject;
}

#endif

namespace Replay
{
struct FacilityDefinition;
struct CompletionPresentationPolicy;

#ifdef MODLOADER_CLIENT_BUILD
/** Intercepts the native completion flow using registered policies and transient proof. */
class CompletionPresentation final
{
public:
    /** Installs optional Client popup and text presentation hooks. */
    static bool Initialize(IPluginSelf* self);

    /** Removes presentation detours and releases artwork before DLL retirement. */
    static void Shutdown();

private:
    /** Borrows one matching facility policy and current playthrough classification synchronously. */
    struct PopupExecutionContext
    {
        SDK::UWorld* World;
        const CompletionPresentationPolicy* Policy;
        CompletionMessageClassification Classification;
    };

    /** Finds the policy whose authored popup matches this native flow event. */
    static const FacilityDefinition* FindPopupFacility(const SDK::UCrFlowEventBase* event);

    /** Removes one required native detour while the ModLoader hook interface is live. */
    static void RemoveHook(HookHandle& hook);

    /** Retires presentation hooks and the retained texture before engine allocator shutdown. */
    static void EngineShutdownCallback();

    /** Builds approved text only when pre-forward native state classified the playthrough. */
    static bool BuildReplacementText(const CompletionPresentationPolicy& policy,
        CompletionMessageClassification classification,
        const SDK::FText* nativeBody, SDK::FText* replacementTitle, SDK::FText* replacementBody);

    /** Creates native FText from UTF-16 for synchronous forwarding. */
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

    /** Establishes event-scoped popup context while preserving the original flow event. */
    static void __fastcall PopupExecuteDetour(
        SDK::UCrPopupWindowFlowEvent* event, SDK::UWorld* world, bool executionFlag);

    /** Substitutes artwork and selects replay text or augments the localized native text. */
    static void __fastcall ShowInfoPopupWindowDetour(
        SDK::ACrPlayerControllerBase* controller, SDK::UTexture2D* image,
        SDK::FText* title, SDK::FText* body, void* closeCallback);

    static IPluginSelf* _self;
    static HookHandle _popupExecuteHook;
    static HookHandle _showInfoPopupWindowHook;
    static NativeApi::PopupExecuteFunction _originalPopupExecute;
    static NativeApi::ShowInfoPopupWindowFunction _originalShowInfoPopupWindow;
    static thread_local PopupExecutionContext* _popupExecutionContext;
    static thread_local bool _insideShowReplacement;
    static bool _engineShutdownCallbackRegistered;
    static bool _engineShutdownStarted;
    static SDK::UObject* _textLibraryDefaultObject;
    static SDK::UFunction* _stringToTextFunction;
    static SDK::UFunction* _textToStringFunction;
};
#endif
}
