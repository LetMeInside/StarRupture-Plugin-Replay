/** Implements the existing Client single-local-pawn occupancy check. */
#include "FacilityOccupancy.h"
#include "Facilities/FacilityDefinition.h"

#ifdef MODLOADER_CLIENT_BUILD
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")
#endif

namespace Replay
{
/** Uses the supplied facility membership predicate on the one local player. */
OccupancyResult FacilityOccupancy::ReadLocalPlayer(
    SDK::UWorld* world, const FacilityDefinition& facility)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || world->NetDriver != nullptr || world->GameState == nullptr
        || world->GameState->Role != SDK::ENetRole::ROLE_Authority
        || world->OwningGameInstance == nullptr
        || world->OwningGameInstance->LocalPlayers.Num() != 1)
    {
        return OccupancyResult::Unknown;
    }

    SDK::ULocalPlayer* localPlayer = world->OwningGameInstance->LocalPlayers[0];
    SDK::APlayerController* controller = localPlayer == nullptr ? nullptr : localPlayer->PlayerController;
    SDK::APawn* pawn = controller == nullptr ? nullptr : controller->Pawn;
    bool inside = false;
    if (pawn == nullptr || pawn->Role != SDK::ENetRole::ROLE_Authority
        || controller->Player != localPlayer || !facility.TryReadPlayerMembership(pawn, inside))
    {
        return OccupancyResult::Unknown;
    }

    return inside ? OccupancyResult::Inside : OccupancyResult::Outside;
#else
    (void)world;
    (void)facility;
    return OccupancyResult::Unknown;
#endif
}
}
