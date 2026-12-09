/** Declares the facility-authored inputs for shared completion interception. */
#pragma once

#include <cstdint>

namespace Replay
{
/** Classifies completion text using evidence captured before native forwarding. */
enum class CompletionMessageClassification : std::uint8_t
{
    Unknown,
    FirstPlaythrough,
    SubsequentPlaythrough
};
}

#ifdef MODLOADER_CLIENT_BUILD
namespace SDK
{
    class AActor;
    class UCrFlowEventBase;
}

namespace Replay
{
class CompletionArtwork;

/** Borrows immutable authored text and matchers and references one facility's artwork cache. */
struct CompletionPresentationPolicy
{
    bool (*MatchesStation)(const SDK::AActor* actor);
    const wchar_t* FlowName;
    bool (*MatchesPopup)(const SDK::UCrFlowEventBase* event);
    const wchar_t* ReplayTitle;
    const wchar_t* ReplayBody;
    const wchar_t* ReplayRewardAppend;
    const wchar_t* FirstCompletionAppend;
    CompletionArtwork& Artwork;
};
}
#endif
