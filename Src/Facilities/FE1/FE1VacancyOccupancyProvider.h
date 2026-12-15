/** Declares FE1's bounded local-participant occupancy observer. */
#pragma once

#include "plugin_interface.h"
#include <cstdint>
#include <vector>

namespace SDK
{
    class AActor;
    class UWorld;
}

namespace Replay
{
struct FacilityRuntimeState;
struct AggregateOccupancySnapshot;

/** Samples the authoritative world roster and publishes aggregate FE1 occupancy. */
class FE1VacancyOccupancyProvider final
{
public:
    /** Enables bounded authoritative roster observation and player lifecycle invalidation. */
    static bool Initialize(IPluginSelf* self);

    /** Drops event registrations, participant baselines and the borrowed loader interface. */
    static void Shutdown();

    /** Marks the current world/load as ready after the native experience callback. */
    static void NotifyExperienceReady(SDK::UWorld* world);

    /** Invalidates one sample at a native login/logout transition boundary. */
    static void NotifyRosterTransition();

    /** Retires reconnect candidates when the matching native world ends. */
    static void NotifyWorldEnding(SDK::UWorld* world);

    /** Classifies the bounded current participant roster during a game-thread tick. */
    static void ObserveTick(SDK::UWorld* world);

private:
    /** Retains only provider-owned identities needed to invalidate roster or pawn replacement. */
    struct ParticipantIdentity
    {
        std::uint64_t ControllerIdentity = 0;
        std::uint64_t PawnIdentity = 0;
    };

    /** Validates one native clock sample and resets baselines at a new load. */
    static bool ObserveGameplayClock(FacilityRuntimeState& state, SDK::UWorld* world,
        double* gameplaySeconds);

    /** Publishes the complete aggregate result or fails closed on unresolved participants. */
    static void PublishSnapshot(FacilityRuntimeState& state, SDK::UWorld* world,
        const AggregateOccupancySnapshot& snapshot, double gameplaySeconds);

    /** Copies this sample's identities and detects join, leave, reconnect or pawn replacement. */
    static bool ObserveParticipantIdentities(const AggregateOccupancySnapshot& snapshot);

    /** Compares the previous and current bounded participant identity vectors. */
    static bool SameParticipants(const AggregateOccupancySnapshot& snapshot);

    /** Receives the post-PostLogin boundary without retaining a controller pointer. */
    static void HandlePlayerJoined(void* playerController);

    /** Receives the pre-Logout boundary without retaining a controller pointer. */
    static void HandlePlayerLeft(void* exitingController);

    static IPluginSelf* _self;
    static SDK::UWorld* _readyWorld;
    static std::uint64_t _readyWorldLoadIdentity;
    static std::vector<ParticipantIdentity> _participants;
    static std::uint64_t _clockWorldLoadIdentity;
    static double _lastGameplaySeconds;
    static bool _hasLastGameplaySeconds;
    static bool _clockInvalid;
    static bool _hasParticipantBaseline;
    static bool _rosterTransitionPending;
};
}
