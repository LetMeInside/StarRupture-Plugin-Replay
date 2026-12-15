/** Defines the fail-closed eligibility rule for shortening the authored completion wait. */
#pragma once

#include "Facilities/FacilityDefinition.h"

namespace Replay
{
/** Allows a repeat wait bypass only when the exact local standalone event is proven. */
class CompletionWaitPolicy final
{
public:
    /** Requires an exact wait, accepted repeat proof, and a standalone gameplay world. */
    static bool ShouldBypassRepeatWait(bool exactWait, bool completionAccepted,
        CompletionMessageClassification classification, bool standaloneWorld)
    {
        return exactWait && completionAccepted && standaloneWorld
            && classification == CompletionMessageClassification::SubsequentPlaythrough;
    }
};
}
