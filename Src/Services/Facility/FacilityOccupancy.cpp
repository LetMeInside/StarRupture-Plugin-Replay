/** Implements bounded aggregate occupancy from the current world's native controller roster. */
#include "FacilityOccupancy.h"
#include "Facilities/FacilityDefinition.h"
#include "Native/NativeApi.h"
#include "Services/GameplayAuthorityService.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
/** Reads the native controller roster and classifies its aggregate facility occupancy. */
AggregateOccupancySnapshot FacilityOccupancy::ReadAggregate(
    SDK::UWorld* world, const FacilityDefinition& facility)
{
    AggregateOccupancySnapshot snapshot{};
    const GameplayAuthorityMode mode = GameplayAuthorityService::ReadMode(world);
    if ((mode != GameplayAuthorityMode::Standalone
            && mode != GameplayAuthorityMode::ListenServer
            && mode != GameplayAuthorityMode::DedicatedServer)
        || !GameplayAuthorityService::IsWorldExperienceReady(world))
    {
        return snapshot;
    }

    SDK::AGameStateBase* gameState = (*NativeApi::Functions().Mapped.WorldGameState.In(world));
    const std::int32_t controllerCount = NativeApi::Functions().GetWorldNumPlayerControllers(world);
    if (gameState == nullptr || controllerCount < 0 || controllerCount > MaximumParticipants)
    {
        return snapshot;
    }

    if (controllerCount == 0
        && (*NativeApi::Functions().Mapped.BaseGameStatePlayerArray.In(gameState)).Num() == 0)
    {
        if (mode == GameplayAuthorityMode::DedicatedServer)
        {
            snapshot.RosterComplete = true;
            snapshot.Classification = OccupancyResult::Outside;
        }
        return snapshot;
    }

    NativeApi::WorldPlayerControllerIterator iterator{};
    if (NativeApi::Functions().GetWorldPlayerControllerIterator(world, &iterator) != &iterator
        || iterator.ControllerArray == nullptr || iterator.Index != 0)
    {
        return snapshot;
    }

    using ControllerArray = SDK::TArray<SDK::TWeakObjectPtr<SDK::APlayerController>>;
    const auto* controllers = static_cast<const ControllerArray*>(iterator.ControllerArray);
    const std::int32_t arrayCount = controllers->Num();
    if (arrayCount < 0 || arrayCount > MaximumParticipants
        || (arrayCount > 0 && !controllers->IsValid()))
    {
        return snapshot;
    }

    snapshot = ReadControllerRoster(world, facility, gameState, controllers, arrayCount);
    if (arrayCount != controllerCount)
    {
        snapshot.RosterComplete = false;
        if (snapshot.Classification == OccupancyResult::Outside)
        {
            snapshot.Classification = OccupancyResult::Unknown;
        }
    }
    return snapshot;
}

/** Resolves the bounded participants and classifies their aggregate occupancy. */
AggregateOccupancySnapshot FacilityOccupancy::ReadControllerRoster(SDK::UWorld* world,
    const FacilityDefinition& facility, SDK::AGameStateBase* gameState,
    const void* controllerArray, std::int32_t controllerCount)
{
    AggregateOccupancySnapshot snapshot{};
    using ControllerArray = SDK::TArray<SDK::TWeakObjectPtr<SDK::APlayerController>>;
    const auto* controllers = static_cast<const ControllerArray*>(controllerArray);
    if (controllers == nullptr)
    {
        return snapshot;
    }

    snapshot.Participants.reserve(static_cast<std::size_t>(controllerCount));
    std::vector<SDK::APlayerState*> seenPlayerStates;
    seenPlayerStates.reserve(static_cast<std::size_t>(controllerCount));
    snapshot.RosterComplete = (*NativeApi::Functions().Mapped.BaseGameStatePlayerArray.In(gameState)).Num()
        == controllerCount;
    bool unresolvedParticipant = false;
    bool confirmedInside = false;
    for (std::int32_t index = 0; index < controllerCount; ++index)
    {
        if (!ReadParticipant(world, facility, gameState, controllers, index, seenPlayerStates,
            snapshot, unresolvedParticipant, confirmedInside))
        {
            snapshot.RosterComplete = false;
            unresolvedParticipant = true;
        }
    }

    if (confirmedInside)
    {
        snapshot.Classification = OccupancyResult::Inside;
    }
    else if (snapshot.RosterComplete && !unresolvedParticipant)
    {
        snapshot.Classification = OccupancyResult::Outside;
    }
    return snapshot;
}

/** Reads and validates one controller while preserving aggregate uncertainty. */
bool FacilityOccupancy::ReadParticipant(SDK::UWorld* world,
    const FacilityDefinition& facility, SDK::AGameStateBase* gameState,
    const void* controllerArray, std::int32_t index,
    std::vector<SDK::APlayerState*>& seenPlayerStates,
    AggregateOccupancySnapshot& snapshot, bool& unresolvedParticipant,
    bool& confirmedInside)
{
    using ControllerArray = SDK::TArray<SDK::TWeakObjectPtr<SDK::APlayerController>>;
    const auto* controllers = static_cast<const ControllerArray*>(controllerArray);
    if (controllers == nullptr || !controllers->IsValidIndex(index))
    {
        return false;
    }

    const auto& controllerWeak = (*controllers)[index];
    if (!NativeApi::Functions().FoundableWeakValid(&controllerWeak))
    {
        return false;
    }

    SDK::APlayerController* controller = controllerWeak.Get();
    return AppendParticipant(world, facility, gameState, controller,
        seenPlayerStates, snapshot, unresolvedParticipant, confirmedInside);
}

/** Adds one current controller after validating world, PlayerState, pawn and facility evidence. */
bool FacilityOccupancy::AppendParticipant(SDK::UWorld* world,
    const FacilityDefinition& facility, SDK::AGameStateBase* gameState,
    SDK::APlayerController* controller,
    std::vector<SDK::APlayerState*>& seenPlayerStates,
    AggregateOccupancySnapshot& snapshot, bool& unresolvedParticipant,
    bool& confirmedInside)
{
    if (controller == nullptr || !IsActorInWorld(controller, world))
    {
        return false;
    }

    SDK::APlayerState* playerState = (*NativeApi::Functions().Mapped.ControllerPlayerState.In(controller));
    for (SDK::APlayerState* seenPlayerState : seenPlayerStates)
    {
        if (playerState != nullptr && seenPlayerState == playerState)
        {
            return false;
        }
    }

    if (playerState != nullptr)
    {
        seenPlayerStates.push_back(playerState);
    }
    ParticipantOccupancy participant{};
    participant.ParticipantIdentity = reinterpret_cast<std::uintptr_t>(controller);
    participant.PawnIdentity = reinterpret_cast<std::uintptr_t>((*NativeApi::Functions().Mapped.ControllerPawn.In(controller)));
    participant.Controller = controller;
    participant.Pawn = (*NativeApi::Functions().Mapped.ControllerPawn.In(controller));
    const bool currentParticipant = IsCurrentParticipant(world, gameState, controller);
    if (!currentParticipant)
    {
        snapshot.RosterComplete = false;
    }
    bool inside = false;
    if (!currentParticipant || participant.Pawn == nullptr
        || !facility.TryReadPlayerMembership((*NativeApi::Functions().Mapped.ControllerPawn.In(controller)), inside))
    {
        unresolvedParticipant = true;
    }
    else if (inside)
    {
        participant.Classification = OccupancyResult::Inside;
        confirmedInside = true;
    }
    else
    {
        participant.Classification = OccupancyResult::Outside;
    }

    snapshot.Participants.push_back(participant);
    return true;
}

/** Confirms controller, PlayerState and pawn world ownership without relying on Role. */
bool FacilityOccupancy::IsCurrentParticipant(SDK::UWorld* world,
    const SDK::AGameStateBase* gameState, const SDK::APlayerController* controller)
{
    if (world == nullptr || gameState == nullptr || controller == nullptr
        || !IsActorInWorld(controller, world) || (*NativeApi::Functions().Mapped.ControllerPlayerState.In(controller)) == nullptr
        || !IsActorInWorld((*NativeApi::Functions().Mapped.ControllerPlayerState.In(controller)), world))
    {
        return false;
    }

    bool foundPlayerState = false;
    for (SDK::APlayerState* playerState : (*NativeApi::Functions().Mapped.BaseGameStatePlayerArray.In(gameState)))
    {
        if (playerState == (*NativeApi::Functions().Mapped.ControllerPlayerState.In(controller)))
        {
            foundPlayerState = true;
            break;
        }
    }

    return foundPlayerState && ((*NativeApi::Functions().Mapped.ControllerPawn.In(controller)) == nullptr || IsActorInWorld((*NativeApi::Functions().Mapped.ControllerPawn.In(controller)), world));
}

/** Confirms the actor's current level belongs to the supplied world. */
bool FacilityOccupancy::IsActorInWorld(const SDK::AActor* actor, SDK::UWorld* world)
{
    if (actor == nullptr || world == nullptr)
    {
        return false;
    }

    const SDK::ULevel* level = actor->GetLevel();
    return level != nullptr && (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) == world;
}
}
