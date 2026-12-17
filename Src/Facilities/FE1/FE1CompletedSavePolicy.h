/** Classifies FE1 progression from authoritative native and replicated state. */
#pragma once

#include "Facilities/FacilityDefinition.h"

#include <cstdint>

namespace Replay
{
/** Owns pure policy decisions for native FE1 save-state completion evidence. */
class FE1CompletedSavePolicy final
{
public:
    /** Describes native progression outcomes used by FE1 lifecycle consumers. */
    enum class Classification
    {
        OriginalProgression = 0,
        CompletedPlaythrough = 1,
        RegeneratedProgression = 2,
        Unknown = 3
    };

    /** Accepts only known, consistent native and replicated Active progression. */
    template <typename State>
    static Classification ClassifyCompletedSave(bool nativeStateKnown,
        State nativeState, bool replicationHelperAvailable, State replicatedState)
    {
        if (nativeStateKnown && replicationHelperAvailable
            && nativeState == State::Active && replicatedState == State::Active)
        {
            return Classification::CompletedPlaythrough;
        }

        return Classification::Unknown;
    }

    /** Distinguishes the two qualified inactive CL-131596 FE1 progression states. */
    static Classification ClassifyInactiveProgression(bool globalInactive,
        bool replicatedInactive, std::int32_t radiation,
        bool exactStationClaimsCompletion)
    {
        if (!globalInactive || !replicatedInactive || exactStationClaimsCompletion)
        {
            return Classification::Unknown;
        }
        if (radiation == 0)
        {
            return Classification::OriginalProgression;
        }
        if (radiation == 1)
        {
            return Classification::RegeneratedProgression;
        }
        return Classification::Unknown;
    }

    /** Maps the qualified native save state to its captured completion presentation. */
    static CompletionMessageClassification ToPresentationClassification(
        Classification classification)
    {
        switch (classification)
        {
        case Classification::OriginalProgression:
            return CompletionMessageClassification::FirstPlaythrough;
        case Classification::RegeneratedProgression:
        case Classification::CompletedPlaythrough:
            return CompletionMessageClassification::SubsequentPlaythrough;
        default:
            return CompletionMessageClassification::Unknown;
        }
    }

    /** Allows startup reset admission only for a qualified completed authoritative save. */
    static bool IsStartupCompletedSaveEligible(bool startupCompletedSaveClassification,
        bool authoritative, bool initializedForWorld, bool sameWorld)
    {
        return authoritative && initializedForWorld && sameWorld
            && startupCompletedSaveClassification;
    }

    /** Accepts only one native completion transition from a qualified captured cycle. */
    static bool AcceptNativeCompletion(CompletionMessageClassification capturedClassification,
        bool sameWorldLoad, bool sameAttempt, bool cycleComplete,
        bool priorGlobalActive, bool currentGlobalActive, bool stationLoading)
    {
        const bool qualifiedClassification =
            capturedClassification == CompletionMessageClassification::FirstPlaythrough
            || capturedClassification == CompletionMessageClassification::SubsequentPlaythrough;
        return qualifiedClassification && sameWorldLoad && sameAttempt
            && !cycleComplete && !priorGlobalActive && currentGlobalActive
            && !stationLoading;
    }


};
}
