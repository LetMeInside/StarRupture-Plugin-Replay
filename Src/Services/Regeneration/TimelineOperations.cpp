/** Applies native operations to a caller-validated timeline. */
#include "TimelineOperations.h"

#include "Chimera_classes.hpp"

namespace Replay
{
/** Rewinds one stopped original sequence and verifies its native playback position. */
bool TimelineOperations::ResetStoppedTimeline(SDK::ACrTimelineEvent* timeline)
{
    if (timeline == nullptr || timeline->CurrentState != SDK::ECrTimelineState::Stopped
        || timeline->RegisteredSpawners.Num() != 0 || timeline->ActiveSpawners.Num() != 0)
    {
        return false;
    }

    timeline->ResetTimeline();
    timeline->CheckpointReached();
    return timeline->CurrentState == SDK::ECrTimelineState::Stopped
        && timeline->GetProgress() == 0.0f;
}

/** Rewinds a native-load-completed sequence only after its owned work is empty. */
bool TimelineOperations::ResetInactiveTimeline(SDK::ACrTimelineEvent* timeline)
{
    const bool resettableState = timeline != nullptr
        && (timeline->CurrentState == SDK::ECrTimelineState::Stopped
            || timeline->CurrentState == SDK::ECrTimelineState::Completed);
    if (!resettableState || timeline->RegisteredSpawners.Num() != 0
        || timeline->ActiveSpawners.Num() != 0)
    {
        return false;
    }

    timeline->ResetTimeline();
    timeline->CheckpointReached();
    return timeline->CurrentState == SDK::ECrTimelineState::Stopped
        && timeline->GetProgress() == 0.0f;
}
}
