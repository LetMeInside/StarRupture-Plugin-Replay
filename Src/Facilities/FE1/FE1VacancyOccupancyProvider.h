/** Declares FE1's bounded local-participant occupancy observer. */
#pragma once

#include "plugin_interface.h"
#include <cstdint>

namespace SDK
{
    class AActor;
    class UWorld;
}

namespace Replay
{
struct FacilityRuntimeState;

/** Samples only the authoritative standalone local pawn and publishes FE1 membership. */
class FE1VacancyOccupancyProvider final
{
public:
    /** Enables bounded tick observation when the clock and membership bindings are available. */
    static bool Initialize(IPluginSelf* self);

    /** Drops the borrowed loader interface and clock baseline during plugin retirement. */
    static void Shutdown();

    /** Classifies the current local participant once during the guarded game-thread tick. */
    static void ObserveTick(SDK::UWorld* world);

private:
    /** Holds one tick's validated identity values and borrowed pawn pointer. */
    struct ParticipantSnapshot
    {
        std::uint64_t ParticipantIdentity = 0;
        std::uint64_t PawnIdentity = 0;
        std::uint64_t AbilitySystemIdentity = 0;
        SDK::AActor* Pawn = nullptr;
        bool IsReady = false;
    };

    /** Reads only the exact current world-to-local-player ownership chain. */
    static ParticipantSnapshot ReadParticipant(SDK::UWorld* world);

    /** Validates an actor's GetLevel result against the already-current world. */
    static bool IsActorInWorld(const SDK::AActor* actor, SDK::UWorld* world);

    /** Validates one native clock sample and resets baselines at a new load. */
    static bool ObserveGameplayClock(FacilityRuntimeState& state, SDK::UWorld* world,
        double* gameplaySeconds);

    /** Publishes one trustworthy membership result with its participant identities. */
    static void PublishMembership(FacilityRuntimeState& state, SDK::UWorld* world,
        const ParticipantSnapshot& participant, bool inside, double gameplaySeconds);

    /** Publishes Unknown while preserving only safely matching departure qualification. */
    static void PublishUnknown(FacilityRuntimeState& state, SDK::UWorld* world,
        const ParticipantSnapshot& participant, double gameplaySeconds);

    static IPluginSelf* _self;
    static std::uint64_t _clockWorldLoadIdentity;
    static double _lastGameplaySeconds;
    static bool _hasLastGameplaySeconds;
    static bool _clockInvalid;
};
}
