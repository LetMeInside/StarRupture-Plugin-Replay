/** Owns native completion hooks, scoped presentation context and popup forwarding. */
#include "CompletionPresentation.h"

#ifdef MODLOADER_CLIENT_BUILD
#include "CompletionArtwork.h"
#include "CompletionPresentationPolicy.h"
#include "CompletionPresentationNetwork.h"
#include "Config/Config.h"
#include "Services/Diagnostics/DebugPerformanceInstrumentation.h"
#include "Facilities/FacilityDefinition.h"
#include "Facilities/FacilityRegistry.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/GameplayAuthorityService.h"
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
HookHandle CompletionPresentation::_popupExecuteHook = nullptr;
HookHandle CompletionPresentation::_showInfoPopupWindowHook = nullptr;
NativeApi::PopupExecuteFunction CompletionPresentation::_originalPopupExecute = nullptr;
NativeApi::ShowInfoPopupWindowFunction CompletionPresentation::_originalShowInfoPopupWindow = nullptr;
thread_local CompletionPresentation::PopupExecutionContext*
    CompletionPresentation::_popupExecutionContext = nullptr;
thread_local bool CompletionPresentation::_insideShowReplacement = false;
bool CompletionPresentation::_engineShutdownCallbackRegistered = false;
bool CompletionPresentation::_engineShutdownStarted = false;
SDK::UObject* CompletionPresentation::_textLibraryDefaultObject = nullptr;
SDK::UFunction* CompletionPresentation::_stringToTextFunction = nullptr;
SDK::UFunction* CompletionPresentation::_textToStringFunction = nullptr;

#ifdef _DEBUG
namespace
{
const char* CompletionClassificationName(CompletionMessageClassification classification)
{
    switch (classification)
    {
    case CompletionMessageClassification::FirstPlaythrough: return "FirstPlaythrough";
    case CompletionMessageClassification::SubsequentPlaythrough: return "SubsequentPlaythrough";
    default: return "Unknown";
    }
}

const char* GameplayModeName(GameplayAuthorityMode mode)
{
    switch (mode)
    {
    case GameplayAuthorityMode::Standalone: return "Standalone";
    case GameplayAuthorityMode::ListenServer: return "ListenServer";
    case GameplayAuthorityMode::Client: return "Client";
    case GameplayAuthorityMode::DedicatedServer: return "DedicatedServer";
    default: return "Unknown";
    }
}

}
#endif

/** Installs the optional Client popup and text presentation hooks. */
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
    _popupExecuteHook = _self->hooks->Hooks->Install(reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().PopupExecute),
        reinterpret_cast<void*>(&PopupExecuteDetour), reinterpret_cast<void**>(&_originalPopupExecute));
    _showInfoPopupWindowHook = _self->hooks->Hooks->Install(reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().ShowInfoPopupWindow),
        reinterpret_cast<void*>(&ShowInfoPopupWindowDetour),
        reinterpret_cast<void**>(&_originalShowInfoPopupWindow));
    if (_popupExecuteHook == nullptr || _showInfoPopupWindowHook == nullptr
        || _originalPopupExecute == nullptr || _originalShowInfoPopupWindow == nullptr)
    {
        Shutdown();
        return false;
    }

    _self->hooks->Engine->RegisterOnShutdown(&EngineShutdownCallback);
    _engineShutdownCallbackRegistered = true;

    LOG_INFO("Replay: optional Client completion presentation hooks installed, artwork initialization remains lazy");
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
    const auto facilities = FacilityRegistry::Definitions();
    for (const FacilityDefinition* facility : facilities)
    {
        if (facility->Completion != nullptr)
        {
            facility->Completion->Artwork.ReleaseTexture(_self);
        }
    }
    _originalPopupExecute = nullptr;
    _originalShowInfoPopupWindow = nullptr;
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
    _textToStringFunction = nullptr;
#ifdef _DEBUG
    LOG_INFO("Replay: presentation shutdown cleanup body completed");
#endif
}

/** Returns the registered facility whose authored popup matches the supplied event. */
const FacilityDefinition* CompletionPresentation::FindPopupFacility(const SDK::UCrFlowEventBase* event)
{
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        if (facility->CompletionFlow != nullptr
            && facility->CompletionFlow->MatchesPopup != nullptr
            && facility->CompletionFlow->MatchesPopup(event)
            && facility->Completion != nullptr)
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
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::CompletionPresentationEngineShutdown);
    _engineShutdownStarted = true;
#ifdef _DEBUG
    LOG_INFO("Replay: engine shutdown presentation callback entered");
#endif
    Shutdown();
#ifdef _DEBUG
    LOG_INFO("Replay: engine shutdown presentation callback returned");
#endif
}

/** Builds replay text only for a known playthrough classification. */
bool CompletionPresentation::BuildReplacementText(const CompletionPresentationPolicy& policy,
    CompletionMessageClassification classification,
    const SDK::FText* nativeBody,
    SDK::FText* replacementTitle, SDK::FText* replacementBody)
{
    if (nativeBody == nullptr || replacementTitle == nullptr || replacementBody == nullptr)
    {
        return false;
    }

    if (!CanBuildCompletionText(classification))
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
            replayBody.append(policy.ReplayRewardAppend);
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

    if (classification != CompletionMessageClassification::FirstPlaythrough)
    {
        return false;
    }
    return AppendFirstCompletionParagraph(nativeBody,
        policy.FirstCompletionAppend, replacementBody);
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
#ifdef _DEBUG
            LOG_INFO("Replay: completion text conversion entering Kismet ProcessEvent function = %p, object = %p",
                _stringToTextFunction, _textLibraryDefaultObject);
#endif
            _textLibraryDefaultObject->ProcessEvent(_stringToTextFunction, parameters.Data());
#ifdef _DEBUG
            LOG_INFO("Replay: completion text conversion Kismet ProcessEvent returned");
#endif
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

#ifdef _DEBUG
        LOG_INFO("Replay: completion native text constructed data = %p", createdText.TextData);
#endif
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

/** Converts borrowed FText through the reflected Kismet function and frees its returned string. */
bool CompletionPresentation::GetLocalizedDisplayString(
    const SDK::FText* text, std::wstring& displayString)
{
    if (text == nullptr || text->TextData == nullptr)
    {
        return false;
    }
    if (_textLibraryDefaultObject == nullptr || _textToStringFunction == nullptr)
    {
        ResolveTextLibrary();
    }
    if (_textLibraryDefaultObject == nullptr || _textToStringFunction == nullptr
        || _self == nullptr || _self->hooks == nullptr || _self->hooks->Memory == nullptr
        || _self->hooks->Memory->Free == nullptr || _self->hooks->Memory->IsAllocatorAvailable == nullptr
        || !_self->hooks->Memory->IsAllocatorAvailable())
    {
        return false;
    }

    const auto& functions = NativeApi::Functions();
    PluginMap::ParamsBlock parameters = PluginMap::ParamsBlockOf(
        functions.TextToStringSize, { &functions.TextToStringInput, &functions.TextToStringOutput });
    if (!parameters || functions.TextToStringInput.resolvedSize != sizeof(SDK::FText)
        || functions.TextToStringOutput.resolvedSize != sizeof(SDK::FString)
        || functions.FunctionFlagsField.offset < 0
        || functions.FunctionFlagsField.resolvedSize != sizeof(SDK::EFunctionFlags)
        || functions.FunctionFlagsField.offset % alignof(SDK::EFunctionFlags) != 0)
    {
        return false;
    }
    auto* input = parameters.Param("InText");
    auto* output = parameters.Param("ReturnValue");
    const auto inputAddress = reinterpret_cast<std::uintptr_t>(input);
    const auto outputAddress = reinterpret_cast<std::uintptr_t>(output);
    const bool slotsOverlap = inputAddress <= outputAddress
        ? outputAddress - inputAddress < functions.TextToStringInput.resolvedSize
        : inputAddress - outputAddress < functions.TextToStringOutput.resolvedSize;
    if (input == nullptr || output == nullptr || slotsOverlap
        || inputAddress % alignof(SDK::FText) != 0 || outputAddress % alignof(SDK::FString) != 0)
    {
        return false;
    }

    // The generated SDK wrapper also borrows the FText value for the synchronous call.
    auto* inputText = ::new (input) SDK::FText(*text);
    auto* returnedString = ::new (output) SDK::FString{};
    auto* functionFlags = reinterpret_cast<SDK::EFunctionFlags*>(
        reinterpret_cast<std::uint8_t*>(_textToStringFunction) + functions.FunctionFlagsField.offset);
    const auto originalFlags = *functionFlags;
    *functionFlags |= static_cast<SDK::EFunctionFlags>(0x400);
    try
    {
#ifdef _DEBUG
        LOG_INFO("Replay: completion text conversion entering reflected ProcessEvent function = %p",
            _textToStringFunction);
#endif
        _textLibraryDefaultObject->ProcessEvent(_textToStringFunction, parameters.Data());
#ifdef _DEBUG
        LOG_INFO("Replay: completion text conversion reflected ProcessEvent returned");
#endif
    }
    catch (...)
    {
        *functionFlags = originalFlags;
        inputText->TextData = nullptr;
        if (returnedString->CStr() != nullptr)
        {
            _self->hooks->Memory->Free(returnedString->CStr());
        }
        return false;
    }
    *functionFlags = originalFlags;
    inputText->TextData = nullptr;
    wchar_t* buffer = returnedString->CStr();
    if (buffer == nullptr)
    {
        return false;
    }
    try
    {
        displayString = returnedString->ToWString();
    }
    catch (...)
    {
        _self->hooks->Memory->Free(buffer);
        return false;
    }
    _self->hooks->Memory->Free(buffer);
    return true;
}

/** Resolves text functions once through ModLoader's resident hash lookup. */
void CompletionPresentation::ResolveTextLibrary()
{
    _textLibraryDefaultObject = nullptr;
    _stringToTextFunction = nullptr;
    _textToStringFunction = nullptr;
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
    _textToStringFunction = textLibraryClass->GetFunction("KismetTextLibrary", "Conv_TextToString");
}

/** Releases an engine-created text history through the matched ITextData Release slot. */
void CompletionPresentation::ReleaseNativeText(SDK::FText* text)
{
    if (text == nullptr || text->TextData == nullptr)
    {
        return;
    }

    using ReleaseTextReferenceFunction = void(__fastcall*)(void*);
#ifdef _DEBUG
    LOG_INFO("Replay: completion FText Release dispatch preparing text = %p, data = %p",
        text, text->TextData);
#endif
    auto** vtable = *reinterpret_cast<void***>(text->TextData);
    void* releaseSlot = vtable != nullptr ? vtable[2] : nullptr;
#ifdef _DEBUG
    LOG_INFO("Replay: completion FText Release entering text = %p, data = %p, vtable = %p, slot2 = %p",
        text, text->TextData, vtable, releaseSlot);
#endif
    reinterpret_cast<ReleaseTextReferenceFunction>(releaseSlot)(text->TextData);
#ifdef _DEBUG
    LOG_INFO("Replay: completion FText Release returned text = %p, data = %p",
        text, text->TextData);
#endif
    text->TextData = nullptr;
}

/** Scopes popup presentation to the event while forwarding the native execution flag. */
void __fastcall CompletionPresentation::PopupExecuteDetour(
    SDK::UCrPopupWindowFlowEvent* event, SDK::UWorld* world, bool executionFlag)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::PopupExecuteDetour);
    if (!ReplayConfig::IsEnabled())
    {
        REPLAY_PERF_FORWARD(replayPerformanceScope,
            _originalPopupExecute(event, world, executionFlag));
        return;
    }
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
            LOG_INFO("Replay: FE1 popup Execute candidate eventClass = %s, object = %s, imageClass = %s, imagePackage = %s, imageName = %s, context = %s, value = %s, worldCurrent = %s",
                event->Class->GetName().c_str(), event->GetName().c_str(),
                imageClass.c_str(), imagePackage.c_str(), imageName.c_str(),
                context.ToString().c_str(), contextValue.ToString().c_str(),
                world != nullptr && world == Replay::FacilityInspection::CurrentWorld(
                    Replay::FacilityLifecycle::RuntimeSelf()) ? "yes" : "no");
        }
    }

    const FacilityDefinition* facility = FindPopupFacility(event);
    if (facility == nullptr || facility->Id != FacilityId::FE1 || facility->Completion == nullptr || world == nullptr
        || world != Replay::FacilityInspection::CurrentWorld(Replay::FacilityLifecycle::RuntimeSelf()))
    {
        REPLAY_PERF_FORWARD(replayPerformanceScope,
            _originalPopupExecute(event, world, executionFlag));
        return;
    }

    const GameplayAuthorityMode mode = GameplayAuthorityService::ReadMode(world);
    const CompletionMessageClassification classification =
        CompletionPresentationNetwork::ReadClassification(world, mode);
#ifdef _DEBUG
    LOG_INFO("Replay: FE1 completion popup classification mode = %s, value = %s(%u)",
        GameplayModeName(mode), CompletionClassificationName(classification),
        static_cast<unsigned>(classification));
#endif
    if (classification == CompletionMessageClassification::Unknown)
    {
#ifdef _DEBUG
        LOG_WARN("Replay: FE1 completion classification is Unknown in mode = %s, forwarding native popup unchanged",
            GameplayModeName(mode));
#endif
        REPLAY_PERF_FORWARD(replayPerformanceScope,
            _originalPopupExecute(event, world, executionFlag));
        return;
    }

    PopupExecutionContext context{world, facility->Completion, classification};
    PopupExecutionContext* previousContext = _popupExecutionContext;
    _popupExecutionContext = &context;

#ifdef _DEBUG
    LOG_INFO("Replay: FE1 completion presentation accepted mode = %s, source = current playthrough state, classification = %s(%u)",
        GameplayModeName(mode), CompletionClassificationName(classification),
        static_cast<unsigned>(classification));
    LOG_INFO("Replay: native FE1 popup Execute entering with local authoritative presentation context");
#endif
    REPLAY_PERF_FORWARD(replayPerformanceScope,
        _originalPopupExecute(event, world, executionFlag));
#ifdef _DEBUG
    LOG_INFO("Replay: native FE1 popup Execute returned with local authoritative presentation context");
#endif
    _popupExecutionContext = previousContext;
}

/** Substitutes the popup image and text, transferring by-value text ownership to the native callee. */
void __fastcall CompletionPresentation::ShowInfoPopupWindowDetour(
    SDK::ACrPlayerControllerBase* controller, SDK::UTexture2D* image,
    SDK::FText* title, SDK::FText* body, void* closeCallback)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::ShowInfoPopupWindowDetour);
    PopupExecutionContext* context = _popupExecutionContext;
    if (!ReplayConfig::IsEnabled() || context == nullptr || context->World != Replay::FacilityInspection::CurrentWorld(Replay::FacilityLifecycle::RuntimeSelf())
        || _insideShowReplacement)
    {
        REPLAY_PERF_FORWARD(replayPerformanceScope,
            _originalShowInfoPopupWindow(controller, image, title, body, closeCallback));
        return;
    }

#ifdef _DEBUG
    LOG_INFO("Replay: completion popup artwork lookup entering classification = %u",
        static_cast<unsigned int>(context->Classification));
#endif
    SDK::UTexture2D* artwork = context->Policy->Artwork.GetTexture(_self);
#ifdef _DEBUG
    LOG_INFO("Replay: completion popup artwork lookup returned texture = %p",
        artwork);
#endif
    SDK::FText replacementTitle{};
    SDK::FText replacementBody{};
    const bool textBuilt = title != nullptr && body != nullptr
        && BuildReplacementText(*context->Policy, context->Classification,
            body, &replacementTitle, &replacementBody);
    const bool built = textBuilt && artwork != nullptr;
    SDK::UTexture2D* forwardedImage = built ? artwork : image;
#ifdef _DEBUG
    LOG_INFO("Replay: completion popup replacement text construction returned built = %s, artworkReady = %s, presentationReady = %s, classification = %s, title = %p, body = %p",
        textBuilt ? "yes" : "no", artwork != nullptr ? "yes" : "no",
        built ? "yes" : "no", CompletionClassificationName(context->Classification), title, body);
#endif
    LOG_INFO("Replay: completion popup forwarding image = %s, text = %s",
        built ? "Replay" : "native", built ? "Replay" : "native");
    if (!built)
    {
        ReleaseNativeText(&replacementTitle);
        ReleaseNativeText(&replacementBody);
#ifdef _DEBUG
        LOG_INFO("Replay: original ShowInfoPopupWindow entering with native text");
#endif
        REPLAY_PERF_FORWARD(replayPerformanceScope,
            _originalShowInfoPopupWindow(controller, forwardedImage, title, body, closeCallback));
#ifdef _DEBUG
        LOG_INFO("Replay: original ShowInfoPopupWindow returned with native text");
#endif
        return;
    }

    _insideShowReplacement = true;
    const bool replacesTitle = context->Classification
        == CompletionMessageClassification::SubsequentPlaythrough;
#ifdef _DEBUG
    LOG_INFO("Replay: original ShowInfoPopupWindow entering with Replay text titleReplaced = %s",
        replacesTitle ? "yes" : "no");
#endif
    REPLAY_PERF_FORWARD(replayPerformanceScope, _originalShowInfoPopupWindow(controller,
        forwardedImage, replacesTitle ? &replacementTitle : title, &replacementBody, closeCallback));
#ifdef _DEBUG
    LOG_INFO("Replay: original ShowInfoPopupWindow returned with Replay text");
#endif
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
