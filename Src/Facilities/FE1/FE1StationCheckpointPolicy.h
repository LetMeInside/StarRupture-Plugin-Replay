/** Classifies native FE1 station checkpoints using the authored parent playback range. */
#pragma once

#include <cmath>

namespace Replay
{
/** Owns the shared interpretation of persisted station state after global activation. */
class FE1StationCheckpointPolicy final
{
public:
    /** Describes the local state supported by the native station record. */
    enum class Classification
    {
        OriginalProgression = 0,
        CompletedLocalPlaythrough = 1,
        PendingFinaleHandoff = 3,
        RegeneratedReplay = 4,
        IncompleteReplay = 5,
        Unknown = 6
    };

    /** Tests the native saved checkpoint against the authored parent range endpoint. */
    template <typename State>
    static bool IsTerminalCheckpoint(State state, float time, bool activated)
    {
        // The parent MovieScene ends at tick 2,873,600 at 24,000 ticks/second.
        constexpr float endpoint = static_cast<float>(2873600.0 / 24000.0);
        return activated && (state == State::ReadyToStart || state == State::Running)
            && std::isfinite(time) && time == endpoint;
    }

    /** Classifies an Active-world record without interpreting wave checkpoints as completion. */
    template <typename State>
    static Classification ClassifyActive(State state, float time, bool activated)
    {
        if (!std::isfinite(time) || time < 0.0f)
        {
            return Classification::Unknown;
        }
        if (IsTerminalCheckpoint(state, time, activated))
        {
            return Classification::CompletedLocalPlaythrough;
        }
        if (activated && state == State::Running && time == 0.0f)
        {
            return Classification::PendingFinaleHandoff;
        }
        if (!activated && state == State::MissingParts && time == 0.0f)
        {
            return Classification::RegeneratedReplay;
        }
        if (activated && ((state == State::ReadyToStart && time == 0.0f)
            || state == State::Starting || state == State::AlienFormDetected))
        {
            return Classification::IncompleteReplay;
        }
        return Classification::Unknown;
    }
};
}
