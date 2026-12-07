/** Declares the native rearm primitive for one supplied timeline. */
#pragma once

namespace SDK
{
    class ACrTimelineEvent;
}

namespace Replay
{
/** Manipulates an already admitted native timeline using its existing game operations. */
class TimelineOperations final
{
public:
    /** Resets a stopped, empty timeline, checkpoints it, and verifies zero progress. */
    static bool ResetStoppedTimeline(SDK::ACrTimelineEvent* timeline);

    /** Rewinds a stopped or load-completed sequence with no owned spawner work. */
    static bool ResetInactiveTimeline(SDK::ACrTimelineEvent* timeline);
};
}
