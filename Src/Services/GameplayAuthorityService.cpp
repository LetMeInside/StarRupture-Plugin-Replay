/** Implements current-world network mode classification and fail-closed mutation admission. */
#include "GameplayAuthorityService.h"

#include "Facility/FacilityInspection.h"
#include "Native/NativeApi.h"
#include "plugin_interface.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
IPluginSelf* GameplayAuthorityService::_self = nullptr;
SDK::UWorld* GameplayAuthorityService::_readinessWorld = nullptr;
std::uint64_t GameplayAuthorityService::_readinessIdentity = 0;
bool GameplayAuthorityService::_experienceReady = false;

/** Stores the borrowed loader interface used for current-world and net-mode checks. */
bool GameplayAuthorityService::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
        || self->hooks->Engine->GetSdkGlobals == nullptr || self->hooks->Engine->IsGameThread == nullptr)
    {
        return false;
    }
#ifdef MODLOADER_CLIENT_BUILD
    if (!NativeApi::Functions().ReadActorNetMode)
#else
    if (self->hooks->NetMode == nullptr || self->hooks->NetMode->GetNetMode == nullptr)
#endif
    {
        return false;
    }

    _self = self;
    return true;
}

/** Clears the borrowed loader interface before plugin retirement. */
void GameplayAuthorityService::Shutdown()
{
    _self = nullptr;
    _readinessWorld = nullptr;
    _readinessIdentity = 0;
    _experienceReady = false;
}

/** Starts a new transient world-load epoch and clears prior readiness. */
void GameplayAuthorityService::BeginWorldLoad(SDK::UWorld* world)
{
    ++_readinessIdentity;
    if (_readinessIdentity == 0)
    {
        ++_readinessIdentity;
    }

    _readinessWorld = world;
    _experienceReady = false;
}

/** Marks only the current world ready after its native experience finishes loading. */
void GameplayAuthorityService::MarkWorldExperienceReady(SDK::UWorld* world)
{
    if (world == nullptr || world != _readinessWorld || _readinessIdentity == 0
        || !IsCurrentGameThreadWorld(world))
    {
        return;
    }

    _experienceReady = true;
}

/** Invalidates only the matching world's readiness epoch during teardown. */
void GameplayAuthorityService::EndWorldLoad(SDK::UWorld* world)
{
    if (world != nullptr && world != _readinessWorld)
    {
        return;
    }

    _readinessWorld = nullptr;
    _experienceReady = false;
    ++_readinessIdentity;
    if (_readinessIdentity == 0)
    {
        ++_readinessIdentity;
    }
}

/** Confirms readiness belongs to the current game-thread world and latest load epoch. */
bool GameplayAuthorityService::IsWorldExperienceReady(SDK::UWorld* world)
{
    return _experienceReady && _readinessIdentity != 0 && world != nullptr
        && world == _readinessWorld && IsCurrentGameThreadWorld(world);
}

/** Confirms the supplied world is the initialized current game-thread world. */
bool GameplayAuthorityService::IsCurrentGameThreadWorld(SDK::UWorld* world)
{
    if (_self == nullptr || world == nullptr || _self->hooks == nullptr
        || _self->hooks->Engine == nullptr || !_self->hooks->Engine->IsGameThread())
    {
        return false;
    }

    if (FacilityInspection::CurrentWorld(_self) != world)
    {
        return false;
    }

    return IsActorInWorld(world->GameState, world)
        && (world->AuthorityGameMode == nullptr
            || IsActorInWorld(world->AuthorityGameMode, world));
}

/** Confirms GameMode and GameState form the live authority pair owned by this world. */
bool GameplayAuthorityService::HasAuthoritativeGameModePair(SDK::UWorld* world)
{
    if (world == nullptr || world->AuthorityGameMode == nullptr || world->GameState == nullptr)
    {
        return false;
    }

    SDK::AGameModeBase* gameMode = world->AuthorityGameMode;
    SDK::AGameStateBase* gameState = world->GameState;
    return IsActorInWorld(gameMode, world) && IsActorInWorld(gameState, world)
        && gameState->AuthorityGameMode == gameMode
        && gameMode->Role == SDK::ENetRole::ROLE_Authority
        && gameState->Role == SDK::ENetRole::ROLE_Authority;
}

/** Confirms the actor's current level belongs to the supplied world. */
bool GameplayAuthorityService::IsActorInWorld(const SDK::AActor* actor, SDK::UWorld* world)
{
    if (actor == nullptr || world == nullptr)
    {
        return false;
    }

    const SDK::ULevel* level = actor->GetLevel();
    return level != nullptr && level->OwningWorld == world;
}

/** Classifies only the current initialized world and checks authority ownership for server modes. */
GameplayAuthorityMode GameplayAuthorityService::ReadMode(SDK::UWorld* world)
{
    if (!IsCurrentGameThreadWorld(world))
    {
        return GameplayAuthorityMode::Unknown;
    }

#ifdef MODLOADER_CLIENT_BUILD
    const int nativeMode = NativeApi::Functions().ReadActorNetMode(world->GameState);
#else
    const int nativeMode = static_cast<int>(_self->hooks->NetMode->GetNetMode());
#endif
    if (nativeMode == static_cast<int>(EPluginNetMode::Client))
    {
        return GameplayAuthorityMode::Client;
    }

    if (nativeMode == static_cast<int>(EPluginNetMode::Standalone) && HasAuthoritativeGameModePair(world))
    {
        return GameplayAuthorityMode::Standalone;
    }

    if (nativeMode == static_cast<int>(EPluginNetMode::ListenServer) && HasAuthoritativeGameModePair(world))
    {
        return GameplayAuthorityMode::ListenServer;
    }

    if (nativeMode == static_cast<int>(EPluginNetMode::DedicatedServer) && HasAuthoritativeGameModePair(world))
    {
        return GameplayAuthorityMode::DedicatedServer;
    }

    return GameplayAuthorityMode::Unknown;
}

/** Allows gameplay mutations only in supported standalone and listen-host worlds. */
bool GameplayAuthorityService::AllowsGameplayMutation(SDK::UWorld* world)
{
    const GameplayAuthorityMode mode = ReadMode(world);
    return mode == GameplayAuthorityMode::Standalone || mode == GameplayAuthorityMode::ListenServer;
}
}
