/** Declares FE1's common completion-flow identity and optional presentation policy. */
#pragma once

#include "Facilities/FacilityDefinition.h"

namespace SDK
{
    class UCrFlowEventBase;
}

namespace Replay
{
#ifdef MODLOADER_CLIENT_BUILD
struct CompletionPresentationPolicy;
#endif

/** Supplies the shared authored FE1 flow identity and exact popup matcher. */
class FE1Completion final
{
public:
    /** Returns the common FE1 completion-flow contract. */
    static const CompletionFlowPolicy& FlowPolicy();

#ifdef MODLOADER_CLIENT_BUILD
    /** Returns the Client's approved completion text and artwork policy. */
    static const CompletionPresentationPolicy& Policy();
#endif

private:
    /** Matches only the authored FE1 popup event, its cooked image, and its context. */
    static bool MatchesPopup(const SDK::UCrFlowEventBase* event);
};
}
