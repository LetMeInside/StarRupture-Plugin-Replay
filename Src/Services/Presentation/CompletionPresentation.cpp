/** Owns native completion hooks, scoped provenance and popup forwarding. */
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
#include <new>
#include <type_traits>

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#include "Engine_parameters.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))

namespace Replay
{
IPluginSelf* CompletionPresentation::_self = nullptr;
HookHandle CompletionPresentation::_flowExecuteHook = nullptr;
HookHandle CompletionPresentation::_flowDeactivateHook = nullptr;
HookHandle CompletionPresentation::_popupExecuteHook = nullptr;
HookHandle CompletionPresentation::_waitFlowEventExecuteHook = nullptr;
HookHandle CompletionPresentation::_showInfoPopupWindowHook = nullptr;
NativeApi::FlowExecuteFunction CompletionPresentation::_originalFlowExecute = nullptr;
NativeApi::FlowDeactivateFunction CompletionPresentation::_originalFlowDeactivate = nullptr;
NativeApi::PopupExecuteFunction CompletionPresentation::_originalPopupExecute = nullptr;
NativeApi::WaitFlowEventExecuteFunction CompletionPresentation::_originalWaitFlowEventExecute = nullptr;
NativeApi::ShowInfoPopupWindowFunction CompletionPresentation::_originalShowInfoPopupWindow = nullptr;
CompletionPresentation::CompletionProof CompletionPresentation::_pendingCompletionFlow{};
SDK::UCrFlowSubsystem* CompletionPresentation::_replayWaitFlow = nullptr;
SDK::UCrFlowSubsystem* CompletionPresentation::_pendingCompletionFlowSubsystem = nullptr;
SDK::UCrWaitFlowEvent* CompletionPresentation::_replayWaitEvent = nullptr;
SDK::UWorld* CompletionPresentation::_replayWaitWorld = nullptr;
thread_local CompletionPresentation::CompletionProof CompletionPresentation::_completionCandidate{};
thread_local CompletionPresentation::PopupExecutionContext*
    CompletionPresentation::_popupExecutionContext = nullptr;
thread_local bool CompletionPresentation::_insideShowReplacement = false;
bool CompletionPresentation::_engineShutdownCallbackRegistered = false;
bool CompletionPresentation::_engineShutdownStarted = false;
SDK::UObject* CompletionPresentation::_textLibraryDefaultObject = nullptr;
SDK::UFunction* CompletionPresentation::_stringToTextFunction = nullptr;

/** Installs all provenance and popup hooks atomically from Replay's perspective. */
bool CompletionPresentation::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Hooks == nullptr
        || self->hooks->Hooks->Install == nullptr || self->hooks->Hooks->Remove == nullptr
        || self->hooks->Engine == nullptr
        || self->hooks->Engine->RegisterOnShutdown == nullptr
        || self->hooks->Engine->UnregisterOnShutdown == nullptr)
    {
        return false;
    }

    _self = self;
    _engineShutdownStarted = false;
    _flowExecuteHook = _self->hooks->Hooks->Install(reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().FlowExecute),
        reinterpret_cast<void*>(&FlowExecuteDetour), reinterpret_cast<void**>(&_originalFlowExecute));
    _flowDeactivateHook = _self->hooks->Hooks->Install(reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().FlowDeactivate),
        reinterpret_cast<void*>(&FlowDeactivateDetour),
        reinterpret_cast<void**>(&_originalFlowDeactivate));
    _waitFlowEventExecuteHook = _self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().WaitFlowEventExecute),
        reinterpret_cast<void*>(&WaitFlowEventExecuteDetour),
        reinterpret_cast<void**>(&_originalWaitFlowEventExecute));
    _popupExecuteHook = _self->hooks->Hooks->Install(reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().PopupExecute),
        reinterpret_cast<void*>(&PopupExecuteDetour), reinterpret_cast<void**>(&_originalPopupExecute));
    _showInfoPopupWindowHook = _self->hooks->Hooks->Install(reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().ShowInfoPopupWindow),
        reinterpret_cast<void*>(&ShowInfoPopupWindowDetour),
        reinterpret_cast<void**>(&_originalShowInfoPopupWindow));
    if (_flowExecuteHook == nullptr || _waitFlowEventExecuteHook == nullptr
        || _flowDeactivateHook == nullptr || _popupExecuteHook == nullptr
        || _showInfoPopupWindowHook == nullptr
        || _originalFlowExecute == nullptr || _originalFlowDeactivate == nullptr
        || _originalWaitFlowEventExecute == nullptr
        || _originalPopupExecute == nullptr || _originalShowInfoPopupWindow == nullptr)
    {
        Shutdown();
        return false;
    }

    _self->hooks->Engine->RegisterOnShutdown(&EngineShutdownCallback);
    _engineShutdownCallbackRegistered = true;

    LOG_INFO("Replay: required completion presentation hooks installed; artwork initialization remains lazy");
    return true;
}

/** Clears provenance and removes all presentation detours before DLL retirement. */
void CompletionPresentation::Shutdown()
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

#ifdef _DEBUG
    LOG_INFO("Replay: presentation shutdown removing ShowInfoPopupWindow hook");
#endif
    RemoveHook(_showInfoPopupWindowHook);
#ifdef _DEBUG
    LOG_INFO("Replay: presentation shutdown ShowInfoPopupWindow hook removal returned");
    LOG_INFO("Replay: presentation shutdown removing popup Execute hook");
#endif
    RemoveHook(_popupExecuteHook);
#ifdef _DEBUG
    LOG_INFO("Replay: presentation shutdown popup Execute hook removal returned");
    LOG_INFO("Replay: presentation shutdown removing wait Execute hook");
#endif
    RemoveHook(_waitFlowEventExecuteHook);
#ifdef _DEBUG
    LOG_INFO("Replay: presentation shutdown wait Execute hook removal returned");
    LOG_INFO("Replay: presentation shutdown removing flow Deactivate hook");
#endif
    RemoveHook(_flowDeactivateHook);
#ifdef _DEBUG
    LOG_INFO("Replay: presentation shutdown flow Deactivate hook removal returned");
    LOG_INFO("Replay: presentation shutdown removing flow Execute hook");
#endif
    RemoveHook(_flowExecuteHook);
#ifdef _DEBUG
    LOG_INFO("Replay: presentation shutdown flow Execute hook removal returned");
#endif
    const auto facilities = FacilityRegistry::Definitions();
    for (const FacilityDefinition* facility : facilities)
    {
        if (facility->Completion != nullptr)
        {
            facility->Completion->Artwork.ReleaseTexture(_self);
        }
    }
    _originalFlowExecute = nullptr;
    _originalFlowDeactivate = nullptr;
    _originalPopupExecute = nullptr;
    _originalWaitFlowEventExecute = nullptr;
    _originalShowInfoPopupWindow = nullptr;
    _pendingCompletionFlow = {};
    _pendingCompletionFlowSubsystem = nullptr;
    ClearReplayWaitBypass(nullptr);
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
    _textLibraryDefaultObject = nullptr;
    _stringToTextFunction = nullptr;
#ifdef _DEBUG
    LOG_INFO("Replay: presentation shutdown cleanup body completed");
#endif
}

/** Clears transient provenance only when its owning world is ending. */
void CompletionPresentation::ClearWorld(SDK::UWorld* world)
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

/** Invalidates replay provenance on native save-load resume. */
void CompletionPresentation::ClearForSaveLoad()
{
    _pendingCompletionFlow = {};
    _pendingCompletionFlowSubsystem = nullptr;
    ClearReplayWaitBypass(nullptr);
    _completionCandidate = {};
}

/** Tests the native current flow array for this exact authored popup event. */
bool CompletionPresentation::CurrentFlowContainsPopup(
    const SDK::UCrFlowSubsystem* flow, const CompletionPresentationPolicy& policy)
{
    if (flow == nullptr)
    {
        return false;
    }

    auto& currentFlow = REPLAY_MAPPED_VALUE(FlowCurrent, flow,
        decltype(SDK::UCrFlowSubsystem::CurrentFlow));
    const auto& events = REPLAY_MAPPED_VALUE(FlowEvents, &currentFlow,
        decltype(SDK::FCrFlowEventCombinedData::FlowEvents));
    for (int32_t index = 0; index < events.Num(); ++index)
    {
        const SDK::UCrFlowEventBase* event = events[index];
        const bool matched = policy.MatchesPopup(event);
        const std::string eventClass = event != nullptr && event->Class != nullptr
            ? event->Class->GetName() : "<null>";
        if (eventClass != "CrPopupWindowFlowEvent")
        {
            LOG_INFO("Replay: FE1 popup flow-event index=%d matched=%s event-class=%s",
                index, matched ? "yes" : "no", eventClass.c_str());
        }
        else
        {
            const auto* popup = static_cast<const SDK::UCrPopupWindowFlowEvent*>(event);
            const auto* image = REPLAY_MAPPED_VALUE(PopupImage, popup,
                decltype(SDK::UCrPopupWindowFlowEvent::Image));
            const auto& context = REPLAY_MAPPED_VALUE(PopupContext, popup,
                decltype(SDK::UCrPopupWindowFlowEvent::Context));
            const auto& contextValue = REPLAY_MAPPED_VALUE(PopupContextValue, popup,
                decltype(SDK::UCrPopupWindowFlowEvent::ContextValue));
            const std::string imageClass = image != nullptr && image->Class != nullptr
                ? image->Class->GetName() : "<null>";
            const std::string imagePackage = image != nullptr && image->Outer != nullptr
                ? image->Outer->Name.GetRawString() : "<null>";
            const std::string imageName = image != nullptr ? image->Name.GetRawString() : "<null>";
            LOG_INFO("Replay: FE1 popup flow-event index=%d matched=%s event-class=%s image-class=%s image-package=%s image-name=%s context=%s value=%s",
                index, matched ? "yes" : "no", eventClass.c_str(), imageClass.c_str(),
                imagePackage.c_str(), imageName.c_str(), context.ToString().c_str(),
                contextValue.ToString().c_str());
        }

        if (matched)
        {
            return true;
        }
    }

    return false;
}

/** Retains the exact 58-second event only when its adjacent FE1 popup is authored and matched. */
void CompletionPresentation::ArmReplayWaitBypass(
    SDK::UCrFlowSubsystem* flow, const CompletionProof& candidate)
{
    if (flow == nullptr || candidate.Classification
        != CompletionMessageClassification::SubsequentPlaythrough
        || !candidate.CompletionAccepted
        || candidate.Facility == nullptr || candidate.Facility->Completion == nullptr
        || candidate.World == nullptr)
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
    SDK::UCrFlowEventBase* popup = events[4];
    const float waitTime = wait != nullptr
        ? REPLAY_MAPPED_VALUE(WaitTime, wait, decltype(SDK::UCrWaitFlowEvent::Time)) : -1.0f;
    if (wait == nullptr || wait->Class == nullptr
        || wait->Class->GetName() != "CrWaitFlowEvent" || waitTime != 58.0f
        || !candidate.Facility->Completion->MatchesPopup(popup))
    {
        return;
    }

    _replayWaitFlow = flow;
    _replayWaitEvent = wait;
    _replayWaitWorld = candidate.World;
    LOG_INFO("Replay: subsequent FE1 flow armed native 58-second wait bypass");
}

/** Clears the retained wait only for its owning flow, or unconditionally on lifecycle retirement. */
void CompletionPresentation::ClearReplayWaitBypass(SDK::UCrFlowSubsystem* flow)
{
    if (flow != nullptr && flow != _replayWaitFlow)
    {
        return;
    }

    _replayWaitFlow = nullptr;
    _replayWaitEvent = nullptr;
    _replayWaitWorld = nullptr;
}

/** Enables replay timing only after the authoritative terminal callback accepts this flow's completion. */
void CompletionPresentation::ConfirmLocalCompletion(SDK::UWorld* world,
    const FacilityDefinition* facility, bool accepted, bool replayRewardGranted)
{
    if (world == nullptr || facility == nullptr || _pendingCompletionFlow.World != world
        || _pendingCompletionFlow.Facility != facility)
    {
        return;
    }

    _pendingCompletionFlow.CompletionAccepted = accepted;
    _pendingCompletionFlow.ReplayRewardGranted = accepted && replayRewardGranted;
    if (!accepted)
    {
        return;
    }

    ArmReplayWaitBypass(_pendingCompletionFlowSubsystem, _pendingCompletionFlow);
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

/** Removes one native detour while the ModLoader hook interface is live. */
void CompletionPresentation::RemoveHook(HookHandle& hook)
{
    if (hook != nullptr && _self != nullptr && _self->hooks != nullptr
        && _self->hooks->Hooks != nullptr && _self->hooks->Hooks->Remove != nullptr)
    {
        _self->hooks->Hooks->Remove(hook);
    }

    hook = nullptr;
}

/** Retires presentation while engine objects, hooks, and allocator are still available. */
void CompletionPresentation::EngineShutdownCallback()
{
    _engineShutdownStarted = true;
#ifdef _DEBUG
    LOG_INFO("Replay: engine shutdown presentation callback entered");
#endif
    Shutdown();
#ifdef _DEBUG
    LOG_INFO("Replay: engine shutdown presentation callback returned");
#endif
}

/** Builds replay text for proven repeats and appends the approved paragraph otherwise. */
bool CompletionPresentation::BuildReplacementText(const CompletionPresentationPolicy& policy,
    CompletionMessageClassification classification, bool replayRewardGranted,
    const SDK::FText* nativeBody,
    SDK::FText* replacementTitle, SDK::FText* replacementBody)
{
    if (nativeBody == nullptr || replacementTitle == nullptr || replacementBody == nullptr)
    {
        return false;
    }

    if (classification == CompletionMessageClassification::SubsequentPlaythrough)
    {
        if (!CreateNativeText(policy.ReplayTitle, replacementTitle))
        {
            return false;
        }

        try
        {
            std::wstring replayBody = policy.ReplayBody;
            if (replayRewardGranted)
            {
                replayBody.append(policy.ReplayRewardAppend);
            }
            if (!CreateNativeText(replayBody.c_str(), replacementBody))
            {
                ReleaseNativeText(replacementTitle);
                return false;
            }
        }
        catch (...)
        {
            ReleaseNativeText(replacementTitle);
            return false;
        }

        return true;
    }

    return AppendFirstCompletionParagraph(
        nativeBody, policy.FirstCompletionAppend, replacementBody);
}

/** Calls the resident Kismet function and verifies the complete native display string. */
bool CompletionPresentation::CreateNativeText(const wchar_t* text, SDK::FText* result)
{
    if (_textLibraryDefaultObject == nullptr)
    {
        ResolveTextLibrary();
    }

    if (text == nullptr || result == nullptr || _textLibraryDefaultObject == nullptr
        || _stringToTextFunction == nullptr)
    {
        return false;
    }

    SDK::FText createdText{};
    try
    {
        const auto& functions = NativeApi::Functions();
        PluginMap::ParamsBlock parameters = PluginMap::ParamsBlockOf(
            functions.StringToTextSize,
            { &functions.StringToTextInput, &functions.StringToTextOutput });
        if (!parameters || functions.StringToTextInput.resolvedSize != sizeof(SDK::FString)
            || functions.StringToTextOutput.resolvedSize != sizeof(SDK::FText)
            || functions.FunctionFlagsField.offset < 0
            || functions.FunctionFlagsField.resolvedSize != sizeof(SDK::EFunctionFlags)
            || functions.FunctionFlagsField.offset % alignof(SDK::EFunctionFlags) != 0)
        {
            return false;
        }
        auto* input = parameters.Param("InString");
        auto* output = parameters.Param("ReturnValue");
        const auto inputAddress = reinterpret_cast<std::uintptr_t>(input);
        const auto outputAddress = reinterpret_cast<std::uintptr_t>(output);
        const bool slotsOverlap = inputAddress <= outputAddress
            ? outputAddress - inputAddress < functions.StringToTextInput.resolvedSize
            : inputAddress - outputAddress < functions.StringToTextOutput.resolvedSize;
        if (input == nullptr || output == nullptr
            || slotsOverlap
            || reinterpret_cast<std::uintptr_t>(input) % alignof(SDK::FString) != 0
            || reinterpret_cast<std::uintptr_t>(output) % alignof(SDK::FText) != 0)
        {
            return false;
        }
        ::new (input) SDK::FString(text);
        auto* returnedText = ::new (output) SDK::FText{};
        auto* functionFlags = reinterpret_cast<SDK::EFunctionFlags*>(
            reinterpret_cast<std::uint8_t*>(_stringToTextFunction)
                + functions.FunctionFlagsField.offset);
        const auto originalFlags = *functionFlags;
        *functionFlags |= static_cast<SDK::EFunctionFlags>(0x400);
        try
        {
            _textLibraryDefaultObject->ProcessEvent(_stringToTextFunction, parameters.Data());
        }
        catch (...)
        {
            *functionFlags = originalFlags;
            ReleaseNativeText(returnedText);
            return false;
        }
        *functionFlags = originalFlags;
        createdText = *returnedText;
        returnedText->TextData = nullptr;
        if (createdText.TextData == nullptr)
        {
            return false;
        }

        std::wstring displayString;
        if (!GetLocalizedDisplayString(&createdText, displayString) || displayString != text)
        {
            LOG_WARN("Replay: native completion text verification failed; retaining original native text");
            ReleaseNativeText(&createdText);
            return false;
        }

        *result = createdText;
        createdText.TextData = nullptr;
        return true;
    }
    catch (...)
    {
        ReleaseNativeText(&createdText);
        return false;
    }
}

/** Appends policy text to the original body's current localized display string. */
bool CompletionPresentation::AppendFirstCompletionParagraph(
    const SDK::FText* nativeBody, const wchar_t* paragraph, SDK::FText* replacementBody)
{
    std::wstring localizedDisplay;
    if (!GetLocalizedDisplayString(nativeBody, localizedDisplay) || localizedDisplay.empty())
    {
        return false;
    }

    try
    {
        std::wstring body = localizedDisplay;
        body.append(paragraph);
        return CreateNativeText(body.c_str(), replacementBody);
    }
    catch (...)
    {
        return false;
    }
}

/** Converts FText through its resident native function and releases the engine FString buffer. */
bool CompletionPresentation::GetLocalizedDisplayString(
    const SDK::FText* text, std::wstring& displayString)
{
    if (text == nullptr || text->TextData == nullptr)
    {
        return false;
    }

    if (_textLibraryDefaultObject == nullptr)
    {
        ResolveTextLibrary();
    }

    if (_self == nullptr || _self->hooks == nullptr || _self->hooks->Memory == nullptr
        || _self->hooks->Memory->Free == nullptr || _self->hooks->Memory->IsAllocatorAvailable == nullptr
        || !_self->hooks->Memory->IsAllocatorAvailable())
    {
        return false;
    }

    if (_self->hooks->Text == nullptr || _self->hooks->Text->Conv_TextToString == nullptr)
    {
        return false;
    }

    using TextToStringFunction = SDK::FString*(__fastcall*)(SDK::FString*, const SDK::FText*);
    const auto address = _self->hooks->Text->Conv_TextToString();
    if (address == 0)
    {
        return false;
    }

    SDK::FString nativeDisplayString{};
    reinterpret_cast<TextToStringFunction>(address)(&nativeDisplayString, text);
    wchar_t* displayBuffer = nativeDisplayString.CStr();
    if (displayBuffer == nullptr)
    {
        return false;
    }

    try
    {
        displayString = nativeDisplayString.ToWString();
    }
    catch (...)
    {
        _self->hooks->Memory->Free(displayBuffer);
        return false;
    }

    _self->hooks->Memory->Free(displayBuffer);
    return true;
}

/** Resolves text functions once through ModLoader's resident hash lookup. */
void CompletionPresentation::ResolveTextLibrary()
{
    _textLibraryDefaultObject = nullptr;
    _stringToTextFunction = nullptr;
    if (_self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
        || !NativeApi::BindAssetLookup(*_self->hooks->Engine))
    {
        return;
    }

    const NativeApi::AssetLookupFunctions& lookup = NativeApi::AssetLookup();
    SDK::UPackage* enginePackage = lookup.FindPackageByName(nullptr, L"/Script/Engine");
    if (enginePackage == nullptr)
    {
        return;
    }

    auto* textLibraryClass = static_cast<SDK::UClass*>(
        lookup.FindObjectByName(nullptr, enginePackage, L"KismetTextLibrary", false));
    if (textLibraryClass == nullptr || textLibraryClass->ClassDefaultObject == nullptr)
    {
        return;
    }

    SDK::UFunction* stringToText = textLibraryClass->GetFunction(
        "KismetTextLibrary", "Conv_StringToText");
    if (stringToText == nullptr)
    {
        return;
    }

    _textLibraryDefaultObject = textLibraryClass->ClassDefaultObject;
    _stringToTextFunction = stringToText;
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

/** Records provenance only when native flow admission changes inactive to active. */
void __fastcall CompletionPresentation::FlowExecuteDetour(
    SDK::UCrFlowSubsystem* flow, const UC::FString& flowName)
{
    if (flow == nullptr)
    {
        _originalFlowExecute(flow, flowName);
        return;
    }

    const CompletionProof candidate = _completionCandidate;
    bool targetFlow = false;
    try
    {
        const std::wstring name = flowName.ToWString();
        targetFlow = candidate.Facility != nullptr && candidate.Facility->Completion != nullptr
            && name == candidate.Facility->Completion->FlowName;
    }
    catch (...)
    {
        targetFlow = false;
    }

    const bool wasActive = REPLAY_MAPPED_VALUE(FlowActive, flow, bool);
    const bool candidateIsCurrent = candidate.World != nullptr
        && candidate.World == Replay::FacilityInspection::CurrentWorld(Replay::FacilityLifecycle::RuntimeSelf());
    if (candidateIsCurrent && targetFlow && _pendingCompletionFlow.World == candidate.World
        && _pendingCompletionFlow.Facility == candidate.Facility)
    {
        _pendingCompletionFlow = {};
    }

    _originalFlowExecute(flow, flowName);

    const bool isActive = REPLAY_MAPPED_VALUE(FlowActive, flow, bool);
    if (targetFlow)
    {
        const bool accepted = candidateIsCurrent && !wasActive && isActive;
        const bool popupMatched = accepted && CurrentFlowContainsPopup(flow, *candidate.Facility->Completion);
        LOG_INFO("Replay: completion flow accepted=%s authored-popup=%s classification=%u",
            accepted ? "yes" : "no", popupMatched ? "yes" : "no",
            static_cast<unsigned int>(candidate.Classification));
        if (popupMatched)
        {
            _pendingCompletionFlow = candidate;
            _pendingCompletionFlowSubsystem = flow;
        }
    }
}

/** Forwards native deactivation and discards any popup token left by an abandoned flow. */
void __fastcall CompletionPresentation::FlowDeactivateDetour(SDK::UCrFlowSubsystem* flow)
{
    _originalFlowDeactivate(flow);
    ClearReplayWaitBypass(flow);
    if (flow == _pendingCompletionFlowSubsystem)
    {
        _pendingCompletionFlowSubsystem = nullptr;
    }
    SDK::UWorld* currentWorld = Replay::FacilityInspection::CurrentWorld(Replay::FacilityLifecycle::RuntimeSelf());
    if (currentWorld == _pendingCompletionFlow.World)
    {
        _pendingCompletionFlow = {};
    }
}

/** Completes the exact replay wait before its native Execute can schedule a timer. */
void __fastcall CompletionPresentation::WaitFlowEventExecuteDetour(
    SDK::UCrWaitFlowEvent* event, SDK::UWorld* world, bool executionFlag)
{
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
        && active != nullptr && *active
        && _pendingCompletionFlow.World == world
        && _pendingCompletionFlow.CompletionAccepted
        && _pendingCompletionFlow.Classification
            == CompletionMessageClassification::SubsequentPlaythrough;
    if (!exactReplayWait)
    {
        _originalWaitFlowEventExecute(event, world, executionFlag);
        return;
    }

    REPLAY_MAPPED_VALUE(WaitWorld, event, decltype(SDK::UCrWaitFlowEvent::World)) = world;
    _replayWaitEvent = nullptr;
    event->Complete();
#ifdef _DEBUG
    LOG_INFO("Replay: native completion wait Complete call returned at event index=3");
#endif
}

/** Scopes popup presentation to the event while forwarding the native execution flag. */
void __fastcall CompletionPresentation::PopupExecuteDetour(
    SDK::UCrPopupWindowFlowEvent* event, SDK::UWorld* world, bool executionFlag)
{
    if (event != nullptr && event->Class != nullptr
        && event->Class->GetName() == "CrPopupWindowFlowEvent")
    {
        const auto* image = REPLAY_MAPPED_VALUE(PopupImage, event,
            decltype(SDK::UCrPopupWindowFlowEvent::Image));
        const auto& contextValue = REPLAY_MAPPED_VALUE(PopupContextValue, event,
            decltype(SDK::UCrPopupWindowFlowEvent::ContextValue));
        if (contextValue.ToString() == "FECompleted"
            || (image != nullptr && image->GetName() == "T_Popup_AfterFe"))
        {
            const auto& context = REPLAY_MAPPED_VALUE(PopupContext, event,
                decltype(SDK::UCrPopupWindowFlowEvent::Context));
            const std::string imageClass = image != nullptr && image->Class != nullptr
                ? image->Class->GetName() : "<null>";
            const std::string imagePackage = image != nullptr && image->Outer != nullptr
                ? image->Outer->Name.GetRawString() : "<null>";
            const std::string imageName = image != nullptr
                ? image->Name.GetRawString() : "<null>";
            LOG_INFO("Replay: FE1 popup Execute candidate event-class=%s object=%s image-class=%s image-package=%s image-name=%s context=%s value=%s world-current=%s",
                event->Class->GetName().c_str(), event->GetName().c_str(),
                imageClass.c_str(), imagePackage.c_str(), imageName.c_str(),
                context.ToString().c_str(), contextValue.ToString().c_str(),
                world != nullptr && world == Replay::FacilityInspection::CurrentWorld(
                    Replay::FacilityLifecycle::RuntimeSelf()) ? "yes" : "no");
        }
    }

    const FacilityDefinition* facility = FindPopupFacility(event);
    if (facility == nullptr || world == nullptr
        || world != Replay::FacilityInspection::CurrentWorld(Replay::FacilityLifecycle::RuntimeSelf()))
    {
        _originalPopupExecute(event, world, executionFlag);
        return;
    }

    const bool matchingCompletionFlow = _pendingCompletionFlow.World == world
        && _pendingCompletionFlow.Facility == facility;
    const auto* replayFlowEvent = _replayWaitFlow != nullptr
        ? REPLAY_MAPPED_VALUE(FlowCurrentEvent, _replayWaitFlow,
            decltype(SDK::UCrFlowSubsystem::CurrentFlowEvent)) : nullptr;
    const auto* replayFlowIndex = _replayWaitFlow != nullptr
        ? &REPLAY_MAPPED_VALUE(FlowCurrentEventIndex, _replayWaitFlow, std::int32_t) : nullptr;
    if (matchingCompletionFlow && _replayWaitWorld == world
        && replayFlowEvent == event && replayFlowIndex != nullptr && *replayFlowIndex == 4)
    {
        ClearReplayWaitBypass(_replayWaitFlow);
    }
    const CompletionMessageClassification classification = matchingCompletionFlow
        ? _pendingCompletionFlow.Classification : CompletionMessageClassification::Unknown;
    const bool rewardGranted = matchingCompletionFlow && _pendingCompletionFlow.CompletionAccepted
        && _pendingCompletionFlow.ReplayRewardGranted;
    PopupExecutionContext context{world, facility->Completion, classification, rewardGranted};
    PopupExecutionContext* previousContext = _popupExecutionContext;
    _popupExecutionContext = &context;
    if (matchingCompletionFlow)
    {
        _pendingCompletionFlow = {};
        _pendingCompletionFlowSubsystem = nullptr;
    }

    LOG_INFO("Replay: authored completion popup executing classification=%u",
        static_cast<unsigned int>(classification));
    _originalPopupExecute(event, world, executionFlag);
#ifdef _DEBUG
    LOG_INFO("Replay: native completion popup Execute call returned");
#endif
    _popupExecutionContext = previousContext;
}

/** Substitutes the popup image and text, transferring by-value text ownership to the native callee. */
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
        && BuildReplacementText(*context->Policy, context->Classification,
            context->ReplayRewardGranted, body, &replacementTitle, &replacementBody);
    LOG_INFO("Replay: completion popup forwarding image=%s text=%s",
        artwork != nullptr ? "Replay" : "native", built ? "Replay" : "native");
    if (!built)
    {
        ReleaseNativeText(&replacementTitle);
        ReleaseNativeText(&replacementBody);
        _originalShowInfoPopupWindow(controller, forwardedImage, title, body, closeCallback);
        return;
    }

    _insideShowReplacement = true;
    const bool replacesTitle = context->Classification
        == CompletionMessageClassification::SubsequentPlaythrough;
    _originalShowInfoPopupWindow(controller, forwardedImage,
        replacesTitle ? &replacementTitle : title, &replacementBody, closeCallback);
    _insideShowReplacement = false;
    // ShowInfoPopupWindow consumes its by-value arguments. Retire only the
    // incoming native arguments that the detour displaced.
    if (replacesTitle)
    {
        ReleaseNativeText(title);
    }
    ReleaseNativeText(body);
}
}
#endif
