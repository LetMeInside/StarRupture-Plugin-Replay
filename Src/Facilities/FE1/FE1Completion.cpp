/** Defines FE1's approved completion copy, authored popup matcher and resource selection. */
#include "FE1Completion.h"

#ifdef MODLOADER_CLIENT_BUILD
#include "FE1Finale.h"
#include "Resources/ReplayCompletionArtworkResource.h"
#include "Services/Presentation/CompletionArtwork.h"
#include "Services/Presentation/CompletionPresentationPolicy.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "CoreUObject_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
namespace
{
    constexpr wchar_t ForgottenEngineFlowName[] = L"After_ForgottenEngine_Activation_Flow";
    constexpr wchar_t ReplayTitle[] = L"THE FORGOTTEN ENGINE HAS BEEN REACTIVATED!";
    constexpr wchar_t ReplayBody[] =
        L"<size size=\"larger\">The Forgotten Engine has been successfully reactivated and the Vermin infestation neutralized.</>\r\n\r\n"
        L"<size size=\"larger\">The Claywood Corporation commends your continued dedication to maintaining its valuable infrastructure.</>\r\n\r\n"
        L"<size size=\"larger\">Radiation levels on Arcadia-7 remain unchanged.</>\r\n\r\n"
        L"<size size=\"larger\">Remember to return regularly to keep the facility free of Vermin. Continued operational efficiency is expected, not optional.</>";
    constexpr wchar_t FirstCompletionAppend[] =
        L"\r\n\r\n<size size=\"larger\">The Claywood Corporation recommends regular inspections of the facility to prevent Vermin recolonization and ensure continued operational efficiency.</>";
}

const CompletionPresentationPolicy& FE1Completion::Policy()
{
    static CompletionArtwork artwork{
        {"FE1", IDR_REPLAY_COMPLETION_ARTWORK, 1672, 941, 1709, 941, 18}
    };
    static const CompletionPresentationPolicy policy{
        FE1Finale::IsExactFinaleStation,
        ForgottenEngineFlowName,
        MatchesPopup,
        ReplayTitle,
        ReplayBody,
        FirstCompletionAppend,
        artwork
    };
    return policy;
}

/** Confirms exact popup class, object name and authored FE1 flow outer. */
bool FE1Completion::MatchesPopup(
    const SDK::UCrFlowEventBase* event)
{
    if (event == nullptr || event->Class == nullptr || event->Outer == nullptr)
    {
        return false;
    }

    if (event->Class != SDK::UCrPopupWindowFlowEvent::StaticClass())
    {
        return false;
    }

    if (event->Class->GetName() != "CrPopupWindowFlowEvent"
        || event->GetName() != "CrPopupWindowFlowEvent_0"
        || event->Outer->GetName() != "After_ForgottenEngine_Activation_Flow")
    {
        return false;
    }

    const auto* popupEvent = static_cast<const SDK::UCrPopupWindowFlowEvent*>(event);
    return popupEvent->Context.ToString() == "OnClientPopup"
        && popupEvent->ContextValue.ToString() == "FECompleted";
}
}
#endif
