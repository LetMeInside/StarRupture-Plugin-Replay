/** Defines FE1's common authored popup matcher and optional Client presentation resources. */
#include "FE1Completion.h"

#include "Native/NativeApi.h"
#include <type_traits>

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#ifdef MODLOADER_CLIENT_BUILD
#include "Resources/ReplayCompletionArtworkResource.h"
#include "Services/Presentation/CompletionArtwork.h"
#include "Services/Presentation/CompletionPresentationPolicy.h"
#endif

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))

namespace Replay
{
namespace
{
    constexpr wchar_t ForgottenEngineFlowName[] = L"After_ForgottenEngine_Activation_Flow";
#ifdef MODLOADER_CLIENT_BUILD
    constexpr wchar_t ReplayTitle[] = L"THE FORGOTTEN ENGINE HAS BEEN REACTIVATED!";
    constexpr wchar_t ReplayBody[] =
        L"<size size=\"larger\">The Forgotten Engine has been successfully reactivated and the Vermin infestation neutralized.</>\r\n\r\n"
        L"<size size=\"larger\">The Claywood Corporation commends your continued dedication to maintaining its valuable infrastructure.</>\r\n\r\n"
        L"<size size=\"larger\">Radiation levels on Arcadia-7 remain unchanged.</>\r\n\r\n"
        L"<size size=\"larger\">Remember to return regularly to keep the facility free of Vermin. Continued operational efficiency is expected, not optional.</>";
    constexpr wchar_t FirstCompletionAppend[] =
        L"\r\n\r\n<size size=\"larger\">The Claywood Corporation recommends regular inspections of the facility to prevent Vermin recolonization and ensure continued operational efficiency.</>";
    constexpr wchar_t ReplayRewardAppend[] =
        L"\r\n\r\n<size size=\"larger\">A special reward awaits you in the Control Room supply crate.</>";
#endif
}

const CompletionFlowPolicy& FE1Completion::FlowPolicy()
{
    static const CompletionFlowPolicy policy{ForgottenEngineFlowName, MatchesPopup};
    return policy;
}

#ifdef MODLOADER_CLIENT_BUILD
const CompletionPresentationPolicy& FE1Completion::Policy()
{
    static CompletionArtwork artwork{
        {"FE1", IDR_REPLAY_COMPLETION_ARTWORK, 1672, 941, 1709, 941, 18}
    };
    static const CompletionPresentationPolicy policy{
        ReplayTitle,
        ReplayBody,
        ReplayRewardAppend,
        FirstCompletionAppend,
        artwork
    };
    return policy;
}
#endif

/** Matches only the authored FE1 popup by event type, cooked image and context.
 * @param event Native flow event from the current flow array or Execute callback.
 * @return True when its exact image package and authored popup context match FE1.
 */
bool FE1Completion::MatchesPopup(
    const SDK::UCrFlowEventBase* event)
{
    if (event == nullptr || event->Class == nullptr)
    {
        return false;
    }

    if (event->Class->GetName() != "CrPopupWindowFlowEvent")
    {
        return false;
    }

    const auto* popupEvent = static_cast<const SDK::UCrPopupWindowFlowEvent*>(event);
    const SDK::UObject* image = REPLAY_MAPPED_VALUE(PopupImage, popupEvent,
        decltype(SDK::UCrPopupWindowFlowEvent::Image));
    const auto& context = REPLAY_MAPPED_VALUE(PopupContext, popupEvent,
        decltype(SDK::UCrPopupWindowFlowEvent::Context));
    const auto& contextValue = REPLAY_MAPPED_VALUE(PopupContextValue, popupEvent,
        decltype(SDK::UCrPopupWindowFlowEvent::ContextValue));
    const bool exactImage = image != nullptr && image->Class != nullptr
        && image->Class->GetName() == "Texture2D" && image->Outer != nullptr
        && image->Outer->Name.GetRawString()
            == "/Game/Chimera/UI/ForgottenEngine/T_Popup_AfterFe"
        && image->Name.GetRawString() == "T_Popup_AfterFe";
    return exactImage
        && context.ToString() == "OnClientPopup"
        && contextValue.ToString() == "FECompleted";
}
}
