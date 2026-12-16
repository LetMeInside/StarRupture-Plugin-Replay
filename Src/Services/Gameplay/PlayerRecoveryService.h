/** Declares shared authoritative recovery for restored participants at a facility-specific unsafe exit. */
#pragma once

#include "Services/Gameplay/PlayerRecoveryPolicy.h"
#include <cstdint>
#include <span>

namespace SDK
{
    class AActor;
    class USceneComponent;
    class UFunction;
    class UWorld;
    struct FVector;
    struct FRotator;
}

namespace Replay
{
struct AggregateOccupancySnapshot;
struct ParticipantOccupancy;
struct PlayerRecoveryDefinition;

/** Evaluates one-shot restored-player candidates and performs only native collision-checked relocation. */
class PlayerRecoveryService final
{
public:
    /** Arms a controller identity without treating PlayerJoined as a restoration boundary. */
    static void OnPlayerJoined(void* playerController, SDK::UWorld* world,
        std::uint64_t worldLoadIdentity);

    /** Retires the matching candidate before native controller teardown. */
    static void OnPlayerLeft(void* playerController);

    /** Drops pending identities when their authoritative world ends. */
    static void OnWorldEnding(SDK::UWorld* world);

    /** Clears all pending candidates and world identity at plugin shutdown. */
    static void Shutdown();

    /** Evaluates individually qualified candidates from the current occupancy snapshot. */
    static bool Observe(SDK::UWorld* world, std::uint64_t worldLoadIdentity,
        const AggregateOccupancySnapshot& snapshot,
        std::span<const PlayerRecoveryDefinition> definitions);

private:
    /** Finds the unique configured native exit actor in its authored resident cell. */
    static bool FindExitDoor(SDK::UWorld* world,
        const PlayerRecoveryDefinition& definition, SDK::ACrMegamachineDoor** door,
        bool* destinationLevelResident);

    /** Evaluates a ready controller/pawn pair and consumes every resolved admission decision once. */
    static PlayerRecoveryCandidateDecision EvaluateCandidate(SDK::UWorld* world,
        std::span<const PlayerRecoveryDefinition> definitions,
        const ParticipantOccupancy& participant,
        const PlayerRecoveryDefinition* qualifiedRegion,
        const PlayerRecoveryDefinition** recoveryDefinition,
        SDK::UFunction** teleportFunction);

    /** Performs one native relocation and validates the resulting root transform. */
    static bool RelocatePlayer(SDK::AActor* pawn,
        const PlayerRecoveryDefinition& definition, SDK::USceneComponent* root,
        const SDK::FRotator& originalRotation, SDK::UFunction* teleportFunction);

    static PlayerRecoveryPolicy _policy;
    static SDK::UWorld* _world;
    static std::uint64_t _worldLoadIdentity;
};
}
