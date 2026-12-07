/** Samples FE1 membership through one bounded local-player ownership chain. */
#include "FE1VacancyOccupancyProvider.h"

#ifdef MODLOADER_CLIENT_BUILD
#include "FE1Facility.h"
#include "Native/NativeApi.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityOccupancy.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include "Services/Facility/FacilityVacancyLifecycle.h"
#include "plugin.h"
#include "plugin_helpers.h"
#include <cmath>

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Engine_classes.hpp"
#include "GameplayAbilities_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
IPluginSelf* FE1VacancyOccupancyProvider::_self = nullptr;
std::uint64_t FE1VacancyOccupancyProvider::_clockWorldLoadIdentity = 0;
double FE1VacancyOccupancyProvider::_lastGameplaySeconds = 0.0;
bool FE1VacancyOccupancyProvider::_hasLastGameplaySeconds = false;
bool FE1VacancyOccupancyProvider::_clockInvalid = false;

/** Enables bounded tick observation when the clock and membership bindings are available. */
bool FE1VacancyOccupancyProvider::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
        || self->hooks->Engine->IsGameThread == nullptr
        || NativeApi::Functions().IsPlayerInForgottenEngine == nullptr
        || NativeApi::Functions().GetGameplayTimeSeconds == nullptr)
    {
        return false;
    }

    _self = self;
    _clockWorldLoadIdentity = 0;
    _lastGameplaySeconds = 0.0;
    _hasLastGameplaySeconds = false;
    _clockInvalid = false;
    LOG_INFO("Replay: FE1 bounded local occupancy observation enabled for standalone Client play");
    return true;
}

/** Drops the borrowed loader interface and clock baseline during plugin retirement. */
void FE1VacancyOccupancyProvider::Shutdown()
{
    _self = nullptr;
    _clockWorldLoadIdentity = 0;
    _lastGameplaySeconds = 0.0;
    _hasLastGameplaySeconds = false;
    _clockInvalid = false;
}

/** Reads only the exact current world-to-local-player ownership chain. */
FE1VacancyOccupancyProvider::ParticipantSnapshot
FE1VacancyOccupancyProvider::ReadParticipant(SDK::UWorld* world)
{
    ParticipantSnapshot snapshot{};
    if (world == nullptr || world != FacilityInspection::CurrentWorld(_self)
        || world->NetDriver != nullptr || world->OwningGameInstance == nullptr
        || world->GameState == nullptr || world->GameState->Role != SDK::ENetRole::ROLE_Authority
        || world->OwningGameInstance->LocalPlayers.Num() != 1)
    {
        return snapshot;
    }

    SDK::ULocalPlayer* localPlayer = world->OwningGameInstance->LocalPlayers[0];
    SDK::APlayerController* controller = localPlayer == nullptr ? nullptr : localPlayer->PlayerController;
    SDK::APawn* pawn = controller == nullptr ? nullptr : controller->Pawn;
    if (localPlayer == nullptr)
    {
        return snapshot;
    }

    snapshot.ParticipantIdentity = reinterpret_cast<std::uintptr_t>(localPlayer);
    if (controller == nullptr || pawn == nullptr || controller->Player != localPlayer
        || controller->Role != SDK::ENetRole::ROLE_Authority
        || !IsActorInWorld(controller, world) || !IsActorInWorld(pawn, world)
        || pawn->Role != SDK::ENetRole::ROLE_Authority || !FE1Facility::IsReadyPlayerPawn(pawn))
    {
        return snapshot;
    }

    snapshot.PawnIdentity = reinterpret_cast<std::uintptr_t>(pawn);
    snapshot.Pawn = pawn;
    snapshot.IsReady = true;
    return snapshot;
}

/** Validates one native clock sample and resets baselines at a new load. */
bool FE1VacancyOccupancyProvider::ObserveGameplayClock(FacilityRuntimeState& state,
    SDK::UWorld* world, double* gameplaySeconds)
{
    if (gameplaySeconds == nullptr || NativeApi::Functions().GetGameplayTimeSeconds == nullptr)
    {
        if (!_clockInvalid)
        {
            FacilityVacancyLifecycle::InvalidateClock(state);
        }
        _clockInvalid = true;
        return false;
    }

    if (_clockWorldLoadIdentity != state.WorldLoadIdentity)
    {
        _clockWorldLoadIdentity = state.WorldLoadIdentity;
        _hasLastGameplaySeconds = false;
        _clockInvalid = false;
    }

    *gameplaySeconds = NativeApi::Functions().GetGameplayTimeSeconds(world);
    const bool finite = std::isfinite(*gameplaySeconds);
    if (!finite || (_hasLastGameplaySeconds && *gameplaySeconds < _lastGameplaySeconds))
    {
        if (!_clockInvalid)
        {
            FacilityVacancyLifecycle::InvalidateClock(state);
        }
        _clockInvalid = true;
        _hasLastGameplaySeconds = finite;
        _lastGameplaySeconds = finite ? *gameplaySeconds : 0.0;
        return false;
    }

    _lastGameplaySeconds = *gameplaySeconds;
    _hasLastGameplaySeconds = true;
    _clockInvalid = false;
    return state.VacancyWorld == world;
}

/** Classifies the current local participant once during the guarded game-thread tick. */
void FE1VacancyOccupancyProvider::ObserveTick(SDK::UWorld* world)
{
    if (world == nullptr || _self == nullptr || _self->hooks == nullptr
        || _self->hooks->Engine == nullptr || _self->hooks->Engine->IsGameThread == nullptr
        || !_self->hooks->Engine->IsGameThread())
    {
        return;
    }

    auto& state = FE1Facility::RuntimeState();
    if (state.VacancyWorld != world || state.WorldLoadIdentity == 0)
    {
        return;
    }

    double gameplaySeconds = 0.0;
    if (!ObserveGameplayClock(state, world, &gameplaySeconds))
    {
        return;
    }

    ParticipantSnapshot participant = ReadParticipant(world);
    if (!participant.IsReady)
    {
        PublishUnknown(state, world, participant, gameplaySeconds);
        return;
    }

    bool inside = false;
    SDK::UCrAbilitySystemComponent* abilitySystem = nullptr;
    if (!FE1Facility::TryReadPlayerMembershipWithAbilitySystem(
        participant.Pawn, inside, &abilitySystem))
    {
        PublishUnknown(state, world, participant, gameplaySeconds);
        return;
    }

    participant.AbilitySystemIdentity = reinterpret_cast<std::uintptr_t>(abilitySystem);
    PublishMembership(state, world, participant, inside, gameplaySeconds);
}

/** Publishes one trustworthy membership result with its participant identities. */
void FE1VacancyOccupancyProvider::PublishMembership(FacilityRuntimeState& state,
    SDK::UWorld* world, const ParticipantSnapshot& participant, bool inside,
    double gameplaySeconds)
{
    VacancyMembershipEvidence evidence{};
    evidence.WorldLoadIdentity = state.WorldLoadIdentity;
    evidence.ParticipantIdentity = participant.ParticipantIdentity;
    evidence.PawnIdentity = participant.PawnIdentity;
    evidence.AbilitySystemIdentity = participant.AbilitySystemIdentity;
    FacilityVacancyLifecycle::ObserveMembership(state, world,
        inside ? OccupancyResult::Inside : OccupancyResult::Outside, evidence, gameplaySeconds);
}

/** Publishes Unknown while preserving only safely matching departure qualification. */
void FE1VacancyOccupancyProvider::PublishUnknown(FacilityRuntimeState& state,
    SDK::UWorld* world, const ParticipantSnapshot& participant, double gameplaySeconds)
{
    VacancyMembershipEvidence evidence{};
    evidence.WorldLoadIdentity = state.WorldLoadIdentity;
    evidence.ParticipantIdentity = participant.ParticipantIdentity;
    evidence.PawnIdentity = participant.PawnIdentity;
    evidence.AbilitySystemIdentity = participant.AbilitySystemIdentity;
    FacilityVacancyLifecycle::ObserveMembership(state, world,
        OccupancyResult::Unknown, evidence, gameplaySeconds);
}

/** Confirms that an actor's current level belongs to the supplied authoritative world. */
bool FE1VacancyOccupancyProvider::IsActorInWorld(const SDK::AActor* actor,
    SDK::UWorld* world)
{
    if (actor == nullptr || world == nullptr)
    {
        return false;
    }

    const SDK::ULevel* level = actor->GetLevel();
    return level != nullptr && level->OwningWorld == world;
}
}
#endif
