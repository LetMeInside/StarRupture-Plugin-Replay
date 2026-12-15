/** Declares the facility-authored inputs for shared completion interception. */
#pragma once

#include <cstdint>

#include "Facilities/FacilityDefinition.h"

namespace Replay
{
/** Limits text construction to an explicit native completion classification. */
constexpr bool CanBuildCompletionText(CompletionMessageClassification classification)
{
    return classification == CompletionMessageClassification::FirstPlaythrough
        || classification == CompletionMessageClassification::SubsequentPlaythrough;
}
}

#ifdef MODLOADER_CLIENT_BUILD
namespace Replay
{
class CompletionArtwork;

/** Borrows approved authored text and references one facility's artwork cache. */
struct CompletionPresentationPolicy
{
    const wchar_t* ReplayTitle;
    const wchar_t* ReplayBody;
    const wchar_t* ReplayRewardAppend;
    const wchar_t* FirstCompletionAppend;
    CompletionArtwork& Artwork;
};
}
#endif
