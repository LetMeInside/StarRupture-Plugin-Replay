/** Declares FE1 finale admission, Mass retirement, identity, and notification services. */
#pragma once

#include "plugin.h"
#include <cstdint>

namespace SDK
{
    class AActor;
    class ACrGameStateBase;
    class ACrTimelineEvent;
    struct FMegamachineTimelineDeviceSaveData;
    class UWorld;
}

namespace Replay
{
/** Supplies the FE1-specific finale Mass operation around the shared reset coordinator. */
class FE1Finale final
{
public:
    /** Preflights required native records and inactive finale Mass work before reset writes. */
    static bool PreflightNativeRegeneration(SDK::UWorld* world);

    /** Retires only the 42 authored inactive finale Mass identities during regeneration. */
    static bool RetireInactiveFinaleSpawnerWork(SDK::UWorld* world);

    /** Identifies the exact authored station actor used by native completion handling. */
    static bool IsExactFinaleStation(const SDK::AActor* actor);

    /** Publishes one fully verified regeneration through existing authoritative presentation. */
    static void NotifyRegenerationSucceeded(SDK::UWorld* world);

#ifdef _DEBUG
    /** Installs native timeline hooks for the Debug only finale combat option. */
    static bool InitializeEventAlienSuppression(IPluginSelf* self);

    /** Removes Debug only timeline hooks before native bindings are retired. */
    static void ShutdownEventAlienSuppression(IPluginSelf* self);
#endif

private:
    /** Validates completion state, required record presence, and radiation for the reset transaction. */
    static bool InspectNativeRegenerationTransactionState(SDK::UWorld* world,
        int32_t* radiation);

#ifdef _DEBUG
    using TimelineEventCallback = void(__fastcall*)(SDK::ACrTimelineEvent*);

    /** Matches the authored wave timeline actor class that owns all three finale waves. */
    static bool IsFinaleWaveEvent(const SDK::ACrTimelineEvent* timelineEvent);

    /** Enters native Playing state for an authored finale wave when Debug combat is disabled. */
    static void __fastcall TimelineEventOnPlayDetour(SDK::ACrTimelineEvent* timelineEvent);

    /** Restores the authored enemy completion requirement after native wave completion. */
    static void __fastcall TimelineEventOnCompletedDetour(
        SDK::ACrTimelineEvent* timelineEvent);
#endif

    static std::uint64_t _notifiedWorldLoadIdentity;
    static std::uint64_t _notifiedRegenerationAttemptIdentity;
#ifdef _DEBUG
    static IPluginSelf* _eventAlienSuppressionSelf;
    static HookHandle _timelineEventOnPlayHook;
    static HookHandle _timelineEventOnCompletedHook;
    static TimelineEventCallback _originalTimelineEventOnPlay;
    static TimelineEventCallback _originalTimelineEventOnCompleted;
#endif
};
}
