/** Owns the optional native completion hooks, scoped provenance and native forwarding. */
#include "CompletionPresentation.h"

#ifdef MODLOADER_CLIENT_BUILD
#include "CompletionArtwork.h"
#include "CompletionPresentationPolicy.h"
#include "Facilities/FacilityDefinition.h"
#include "Facilities/FacilityRegistry.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "plugin_helpers.h"

#include <string>

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
IPluginSelf* CompletionPresentation::_self = nullptr;
HookHandle CompletionPresentation::_mainEngineCompletedHook = nullptr;
HookHandle CompletionPresentation::_flowExecuteHook = nullptr;
HookHandle CompletionPresentation::_flowDeactivateHook = nullptr;
HookHandle CompletionPresentation::_popupExecuteHook = nullptr;
HookHandle CompletionPresentation::_showInfoPopupWindowHook = nullptr;
NativeApi::MainEngineCompletedFunction CompletionPresentation::_originalMainEngineCompleted = nullptr;
NativeApi::FlowExecuteFunction CompletionPresentation::_originalFlowExecute = nullptr;
NativeApi::FlowDeactivateFunction CompletionPresentation::_originalFlowDeactivate = nullptr;
NativeApi::PopupExecuteFunction CompletionPresentation::_originalPopupExecute = nullptr;
NativeApi::ShowInfoPopupWindowFunction CompletionPresentation::_originalShowInfoPopupWindow = nullptr;
CompletionPresentation::ReplayProof CompletionPresentation::_armedReplay{};
CompletionPresentation::ReplayProof CompletionPresentation::_pendingReplayFlow{};
thread_local CompletionPresentation::ReplayProof CompletionPresentation::_completionCandidate{};
thread_local CompletionPresentation::PopupExecutionContext*
    CompletionPresentation::_popupExecutionContext = nullptr;
thread_local bool CompletionPresentation::_insideShowReplacement = false;

/** Installs all provenance and popup hooks atomically from Replay's perspective. */
bool CompletionPresentation::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Hooks == nullptr
        || self->hooks->Hooks->Install == nullptr || self->hooks->Hooks->Remove == nullptr
        || Replay::NativeApi::Functions().MainEngineCompleted == nullptr || Replay::NativeApi::Functions().FlowExecute == nullptr
        || Replay::NativeApi::Functions().FlowDeactivate == nullptr || Replay::NativeApi::Functions().PopupExecute == nullptr
        || Replay::NativeApi::Functions().ShowInfoPopupWindow == nullptr)
    {
        return false;
    }

    _self = self;
    _mainEngineCompletedHook = _self->hooks->Hooks->Install(reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().MainEngineCompleted),
        reinterpret_cast<void*>(&MainEngineCompletedDetour),
        reinterpret_cast<void**>(&_originalMainEngineCompleted));
    _flowExecuteHook = _self->hooks->Hooks->Install(reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().FlowExecute),
        reinterpret_cast<void*>(&FlowExecuteDetour), reinterpret_cast<void**>(&_originalFlowExecute));
    _flowDeactivateHook = _self->hooks->Hooks->Install(reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().FlowDeactivate),
        reinterpret_cast<void*>(&FlowDeactivateDetour),
        reinterpret_cast<void**>(&_originalFlowDeactivate));
    _popupExecuteHook = _self->hooks->Hooks->Install(reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().PopupExecute),
        reinterpret_cast<void*>(&PopupExecuteDetour), reinterpret_cast<void**>(&_originalPopupExecute));
    _showInfoPopupWindowHook = _self->hooks->Hooks->Install(reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().ShowInfoPopupWindow),
        reinterpret_cast<void*>(&ShowInfoPopupWindowDetour),
        reinterpret_cast<void**>(&_originalShowInfoPopupWindow));
    if (_mainEngineCompletedHook == nullptr || _flowExecuteHook == nullptr
        || _flowDeactivateHook == nullptr || _popupExecuteHook == nullptr
        || _showInfoPopupWindowHook == nullptr || _originalMainEngineCompleted == nullptr
        || _originalFlowExecute == nullptr || _originalFlowDeactivate == nullptr
        || _originalPopupExecute == nullptr || _originalShowInfoPopupWindow == nullptr)
    {
        Shutdown();
        return false;
    }

    LOG_INFO("Replay: optional completion presentation hooks installed; artwork initialization remains lazy");
    return true;
}

/** Clears provenance and removes all presentation detours before DLL retirement. */
void CompletionPresentation::Shutdown()
{
    RemoveHook(_showInfoPopupWindowHook);
    RemoveHook(_popupExecuteHook);
    RemoveHook(_flowDeactivateHook);
    RemoveHook(_flowExecuteHook);
    RemoveHook(_mainEngineCompletedHook);
    const auto facilities = FacilityRegistry::Definitions();
    for (const FacilityDefinition* facility : facilities)
    {
        if (facility->Completion != nullptr)
        {
            facility->Completion->Artwork.ReleaseTexture(_self);
        }
    }
    _originalMainEngineCompleted = nullptr;
    _originalFlowExecute = nullptr;
    _originalFlowDeactivate = nullptr;
    _originalPopupExecute = nullptr;
    _originalShowInfoPopupWindow = nullptr;
    _armedReplay = {};
    _pendingReplayFlow = {};
    _completionCandidate = {};
    _popupExecutionContext = nullptr;
    _insideShowReplacement = false;
    for (const FacilityDefinition* facility : facilities)
    {
        if (facility->Completion != nullptr)
        {
            facility->Completion->Artwork.ClearAttempt();
        }
    }
    _self = nullptr;
}

/** Arms proof after the facility verifies its native finale preparation. */
void CompletionPresentation::ArmReplayCompletion(const FacilityDefinition& facility, SDK::UWorld* world)
{
    if (world == nullptr || _mainEngineCompletedHook == nullptr || facility.Completion == nullptr)
    {
        return;
    }

    _armedReplay = {world, &facility};
    _pendingReplayFlow = {};
}

/** Clears transient provenance only when its owning world is ending. */
void CompletionPresentation::ClearWorld(SDK::UWorld* world)
{
    if (world == nullptr || world == _armedReplay.World)
    {
        _armedReplay = {};
    }

    if (world == nullptr || world == _pendingReplayFlow.World)
    {
        _pendingReplayFlow = {};
    }
}

/** Invalidates replay provenance on native save-load resume. */
void CompletionPresentation::ClearForSaveLoad()
{
    ClearWorld(nullptr);
}

/** Tests the native current flow array for this exact authored popup event. */
bool CompletionPresentation::CurrentFlowContainsPopup(
    const SDK::UCrFlowSubsystem* flow, const CompletionPresentationPolicy& policy)
{
    if (flow == nullptr)
    {
        return false;
    }

    const auto& events = flow->CurrentFlow.FlowEvents;
    for (int32_t index = 0; index < events.Num(); ++index)
    {
        if (policy.MatchesPopup(events[index]))
        {
            return true;
        }
    }

    return false;
}

/** Returns the registered facility whose authored popup matches the supplied event. */
const FacilityDefinition* CompletionPresentation::FindPopupFacility(const SDK::UCrFlowEventBase* event)
{
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        if (facility->Completion != nullptr && facility->Completion->MatchesPopup(event))
        {
            return facility;
        }
    }
    return nullptr;
}

/** Removes one optional native detour while the ModLoader hook interface is live. */
void CompletionPresentation::RemoveHook(HookHandle& hook)
{
    if (hook != nullptr && _self != nullptr && _self->hooks != nullptr
        && _self->hooks->Hooks != nullptr && _self->hooks->Hooks->Remove != nullptr)
    {
        _self->hooks->Hooks->Remove(hook);
    }

    hook = nullptr;
}

/** Builds one approved body and, for replay only, the replacement title. */
bool CompletionPresentation::BuildReplacementText(const CompletionPresentationPolicy& policy, bool replayCompletion,
    const SDK::FText* nativeBody, SDK::FText* replacementTitle, SDK::FText* replacementBody)
{
    if (nativeBody == nullptr || replacementTitle == nullptr || replacementBody == nullptr)
    {
        return false;
    }

    if (replayCompletion)
    {
        if (!CreateNativeText(policy.ReplayTitle, replacementTitle))
        {
            return false;
        }

        if (!CreateNativeText(policy.ReplayBody, replacementBody))
        {
            ReleaseNativeText(replacementTitle);
            return false;
        }

        return true;
    }

    return AppendFirstCompletionParagraph(nativeBody, policy.FirstCompletionAppend, replacementBody);
}

/** Calls the matched native FText::FromString overload without reflected class lookup. */
bool CompletionPresentation::CreateNativeText(const wchar_t* text, SDK::FText* result)
{
    if (text == nullptr || result == nullptr || Replay::NativeApi::Functions().FTextFromWideString == nullptr)
    {
        return false;
    }

    try
    {
        return Replay::NativeApi::Functions().FTextFromWideString(result, text) == result && result->TextData != nullptr;
    }
    catch (...)
    {
        return false;
    }
}

/** Appends policy text to the original body's current localized display string. */
bool CompletionPresentation::AppendFirstCompletionParagraph(
    const SDK::FText* nativeBody, const wchar_t* paragraph, SDK::FText* replacementBody)
{
    const UC::FString* localizedDisplay = GetLocalizedDisplayString(nativeBody);
    if (localizedDisplay == nullptr || !*localizedDisplay)
    {
        return false;
    }

    try
    {
        std::wstring body = localizedDisplay->ToWString();
        body.append(paragraph);
        return CreateNativeText(body.c_str(), replacementBody);
    }
    catch (...)
    {
        return false;
    }
}

/** Reads ITextData::GetDisplayString while the source FText owns its history. */
const UC::FString* CompletionPresentation::GetLocalizedDisplayString(
    const SDK::FText* text)
{
    if (text == nullptr || text->TextData == nullptr)
    {
        return nullptr;
    }

    using GetDisplayStringFunction = const UC::FString*(__fastcall*)(void*);
    auto** vtable = *reinterpret_cast<void***>(text->TextData);
    return reinterpret_cast<GetDisplayStringFunction>(vtable[5])(text->TextData);
}

/** Releases an engine-created text history through the matched ITextData Release slot. */
void CompletionPresentation::ReleaseNativeText(SDK::FText* text)
{
    if (text == nullptr || text->TextData == nullptr)
    {
        return;
    }

    using ReleaseTextReferenceFunction = void(__fastcall*)(void*);
    auto** vtable = *reinterpret_cast<void***>(text->TextData);
    reinterpret_cast<ReleaseTextReferenceFunction>(vtable[2])(text->TextData);
    text->TextData = nullptr;
}

/** Consumes a reset arm only for the exact station's native successful completion. */
void __fastcall CompletionPresentation::MainEngineCompletedDetour(
    SDK::ACrMegamachineMainEngine* station)
{
    SDK::UWorld* world = Replay::FacilityInspection::CurrentWorld(Replay::FacilityLifecycle::RuntimeSelf());
    const SDK::ULevel* stationLevel = station != nullptr ? station->GetLevel() : nullptr;
    const ReplayProof candidate = _armedReplay;
    if (world == nullptr || world != candidate.World || station == nullptr
        || stationLevel == nullptr || stationLevel->OwningWorld != world
        || candidate.Facility == nullptr || !candidate.Facility->Completion->MatchesStation(station))
    {
        _originalMainEngineCompleted(station);
        return;
    }

    _armedReplay = {};
    const ReplayProof previousCandidate = _completionCandidate;
    _completionCandidate = candidate;
    _originalMainEngineCompleted(station);
    _completionCandidate = previousCandidate;
}

/** Records provenance only when native flow admission changes inactive to active. */
void __fastcall CompletionPresentation::FlowExecuteDetour(
    SDK::UCrFlowSubsystem* flow, const UC::FString& flowName)
{
    if (flow == nullptr)
    {
        _originalFlowExecute(flow, flowName);
        return;
    }

    const ReplayProof candidate = _completionCandidate;
    bool targetFlow = false;
    try
    {
        const std::wstring name = flowName.ToWString();
        targetFlow = candidate.Facility != nullptr && name == candidate.Facility->Completion->FlowName;
    }
    catch (...)
    {
        targetFlow = false;
    }

    const bool wasActive = *reinterpret_cast<const bool*>(
        reinterpret_cast<const std::uint8_t*>(flow) + 0xAC);
    const bool candidateIsCurrent = candidate.World != nullptr
        && candidate.World == Replay::FacilityInspection::CurrentWorld(Replay::FacilityLifecycle::RuntimeSelf());
    _originalFlowExecute(flow, flowName);

    const bool isActive = *reinterpret_cast<const bool*>(
        reinterpret_cast<const std::uint8_t*>(flow) + 0xAC);
    if (candidateIsCurrent && targetFlow && !wasActive && isActive
        && CurrentFlowContainsPopup(flow, *candidate.Facility->Completion))
    {
        _pendingReplayFlow = candidate;
    }
}

/** Forwards native deactivation and discards any popup token left by an abandoned flow. */
void __fastcall CompletionPresentation::FlowDeactivateDetour(SDK::UCrFlowSubsystem* flow)
{
    _originalFlowDeactivate(flow);
    SDK::UWorld* currentWorld = Replay::FacilityInspection::CurrentWorld(Replay::FacilityLifecycle::RuntimeSelf());
    if (currentWorld == _pendingReplayFlow.World)
    {
        _pendingReplayFlow = {};
    }
}

/** Establishes event-scoped popup context while preserving the original flow event. */
void __fastcall CompletionPresentation::PopupExecuteDetour(
    SDK::UCrPopupWindowFlowEvent* event, SDK::UWorld* world)
{
    const FacilityDefinition* facility = FindPopupFacility(event);
    if (facility == nullptr || world == nullptr
        || world != Replay::FacilityInspection::CurrentWorld(Replay::FacilityLifecycle::RuntimeSelf()))
    {
        _originalPopupExecute(event, world);
        return;
    }

    PopupExecutionContext context{world, facility->Completion,
        _pendingReplayFlow.World == world && _pendingReplayFlow.Facility == facility};
    PopupExecutionContext* previousContext = _popupExecutionContext;
    _popupExecutionContext = &context;
    if (context.IsReplayCompletion)
    {
        _pendingReplayFlow = {};
    }

    _originalPopupExecute(event, world);
    _popupExecutionContext = previousContext;
}

/** Replaces artwork for each matching facility popup and text only when replay provenance is known. */
void __fastcall CompletionPresentation::ShowInfoPopupWindowDetour(
    SDK::ACrPlayerControllerBase* controller, SDK::UTexture2D* image,
    SDK::FText* title, SDK::FText* body, void* closeCallback)
{
    PopupExecutionContext* context = _popupExecutionContext;
    if (context == nullptr || context->World != Replay::FacilityInspection::CurrentWorld(Replay::FacilityLifecycle::RuntimeSelf())
        || _insideShowReplacement)
    {
        _originalShowInfoPopupWindow(controller, image, title, body, closeCallback);
        return;
    }

    SDK::UTexture2D* artwork = context->Policy->Artwork.GetTexture(_self);
    SDK::UTexture2D* forwardedImage = artwork != nullptr ? artwork : image;
    SDK::FText replacementTitle{};
    SDK::FText replacementBody{};
    const bool built = title != nullptr && body != nullptr
        && BuildReplacementText(*context->Policy, context->IsReplayCompletion, body, &replacementTitle, &replacementBody);
    if (!built)
    {
        ReleaseNativeText(&replacementTitle);
        ReleaseNativeText(&replacementBody);
        _originalShowInfoPopupWindow(controller, forwardedImage, title, body, closeCallback);
        return;
    }

    _insideShowReplacement = true;
    const SDK::FText* forwardedTitle = context->IsReplayCompletion ? &replacementTitle : title;
    _originalShowInfoPopupWindow(controller, forwardedImage,
        const_cast<SDK::FText*>(forwardedTitle), &replacementBody, closeCallback);
    _insideShowReplacement = false;
    ReleaseNativeText(&replacementTitle);
    ReleaseNativeText(&replacementBody);
}
}
#endif
