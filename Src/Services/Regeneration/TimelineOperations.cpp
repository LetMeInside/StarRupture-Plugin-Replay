/** Applies native operations to a caller-validated timeline. */
#include "TimelineOperations.h"

#ifdef MODLOADER_CLIENT_BUILD
#include "Chimera_classes.hpp"
#endif

namespace Replay
{
/** Rewinds one stopped original sequence and verifies its native playback position. */
bool TimelineOperations::ResetStoppedTimeline(SDK::ACrTimelineEvent* timeline)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (timeline == nullptr || timeline->CurrentState != SDK::ECrTimelineState::Stopped
        || timeline->RegisteredSpawners.Num() != 0 || timeline->ActiveSpawners.Num() != 0)
    {
        return false;
    }

    timeline->ResetTimeline();
    timeline->CheckpointReached();
    return timeline->CurrentState == SDK::ECrTimelineState::Stopped
        && timeline->GetProgress() == 0.0f;
#else
    (void)timeline;
    return false;
#endif
}
}
