/** Declares FE1 finale admission, Mass retirement, identity, and notification services. */
#pragma once

#include <cstdint>

namespace SDK
{
    class AActor;
    class ACrGameStateBase;
    struct FMegamachineTimelineDeviceSaveData;
    class UWorld;
}

namespace Replay
{
/** Supplies the FE1-specific finale Mass operation around the shared reset coordinator. */
class FE1Finale final
{
public:
    /** Preflights the exact completed station and inactive finale Mass work before reset writes. */
    static bool PreflightNativeRegeneration(SDK::UWorld* world);

    /** Retires only the 42 authored inactive finale Mass identities during regeneration. */
    static bool RetireInactiveFinaleSpawnerWork(SDK::UWorld* world);

    /** Identifies the exact authored station actor used by native completion handling. */
    static bool IsExactFinaleStation(const SDK::AActor* actor);

    /** Publishes one fully verified regeneration through existing authoritative presentation. */
    static void NotifyRegenerationSucceeded(SDK::UWorld* world);

private:
    /** Validates native Active, helper agreement, radiation, and the exact Running station record. */
    static bool InspectNativeRegenerationOwnerState(SDK::UWorld* world,
        int32_t* radiation);

    static std::uint64_t _notifiedWorldLoadIdentity;
    static std::uint64_t _notifiedRegenerationAttemptIdentity;
};
}
