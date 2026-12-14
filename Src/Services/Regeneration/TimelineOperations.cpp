/** Applies native operations to a caller-validated timeline. */
#include "TimelineOperations.h"

#include "Native/NativeApi.h"
#include "Chimera_classes.hpp"

#include <type_traits>

namespace Replay
{
#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))
/** Rewinds one stopped original sequence and verifies its native playback position. */
bool TimelineOperations::ResetStoppedTimeline(SDK::ACrTimelineEvent* timeline)
{
    if (timeline == nullptr || REPLAY_MAPPED_VALUE(TimelineCurrentState, timeline, decltype(SDK::ACrTimelineEvent::CurrentState)) != SDK::ECrTimelineState::Stopped
        || REPLAY_MAPPED_VALUE(RegisteredSpawners, timeline, decltype(SDK::ACrTimelineEvent::RegisteredSpawners)).Num() != 0 || REPLAY_MAPPED_VALUE(ActiveSpawners, timeline, decltype(SDK::ACrTimelineEvent::ActiveSpawners)).Num() != 0)
    {
        return false;
    }

    timeline->ResetTimeline();
    timeline->CheckpointReached();
    return REPLAY_MAPPED_VALUE(TimelineCurrentState, timeline, decltype(SDK::ACrTimelineEvent::CurrentState)) == SDK::ECrTimelineState::Stopped
        && timeline->GetProgress() == 0.0f;
}

/** Rewinds a native-load-completed sequence only after its owned work is empty. */
bool TimelineOperations::ResetInactiveTimeline(SDK::ACrTimelineEvent* timeline)
{
    const bool resettableState = timeline != nullptr
        && (REPLAY_MAPPED_VALUE(TimelineCurrentState, timeline, decltype(SDK::ACrTimelineEvent::CurrentState)) == SDK::ECrTimelineState::Stopped
            || REPLAY_MAPPED_VALUE(TimelineCurrentState, timeline, decltype(SDK::ACrTimelineEvent::CurrentState)) == SDK::ECrTimelineState::Completed);
    if (!resettableState || REPLAY_MAPPED_VALUE(RegisteredSpawners, timeline, decltype(SDK::ACrTimelineEvent::RegisteredSpawners)).Num() != 0
        || REPLAY_MAPPED_VALUE(ActiveSpawners, timeline, decltype(SDK::ACrTimelineEvent::ActiveSpawners)).Num() != 0)
    {
        return false;
    }

    timeline->ResetTimeline();
    timeline->CheckpointReached();
    return REPLAY_MAPPED_VALUE(TimelineCurrentState, timeline, decltype(SDK::ACrTimelineEvent::CurrentState)) == SDK::ECrTimelineState::Stopped
        && timeline->GetProgress() == 0.0f;
}
}
