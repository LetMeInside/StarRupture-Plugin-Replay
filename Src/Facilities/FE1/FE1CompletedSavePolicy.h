/** Classifies FE1 completion from the native progression and station evidence. */
#pragma once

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
        CompletedLocalPlaythrough = 1,
        RegeneratedProgression = 2,
        Unknown = 3
    };

    /** Requires native global completion and the exact activated Running station record. */
    template <typename State>
    static Classification ClassifyCompletedSave(bool globalActive,
        bool exactStationRecord, State state, bool activated)
    {
        if (globalActive && exactStationRecord && activated && state == State::Running)
        {
            return Classification::CompletedLocalPlaythrough;
        }

        return Classification::Unknown;
    }


};
}
