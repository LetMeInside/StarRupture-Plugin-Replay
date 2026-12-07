/** Declares the immutable presentation policy for FE1's authored completion. */
#pragma once

#ifdef MODLOADER_CLIENT_BUILD
namespace SDK
{
    class UCrFlowEventBase;
}

namespace Replay
{
struct CompletionPresentationPolicy;

/** Supplies current FE1 completion identities, exact approved text and artwork selection. */
class FE1Completion final
{
public:
    /** Returns the FE1 policy to its registered facility definition. */
    static const CompletionPresentationPolicy& Policy();

private:
    /** Matches only the authored FE1 popup event, its flow outer, and its context. */
    static bool MatchesPopup(const SDK::UCrFlowEventBase* event);
};
}
#endif
