/** Declares the shared classification and mutation gate for the current gameplay world. */
#pragma once

#include <cstdint>
#include "plugin_interface.h"

namespace SDK
{
    class AActor;
    class UWorld;
}

namespace Replay
{
/** Identifies the native network mode only after validating the current world context. */
enum class GameplayAuthorityMode
{
    Standalone,
    ListenServer,
    Client,
    DedicatedServer,
    Unknown
};

/** Owns world-scoped authority checks and the currently supported mutation policy. */
class GameplayAuthorityService final
{
public:
    /** Stores the borrowed loader interface used for current-world and net-mode checks. */
    static bool Initialize(IPluginSelf* self);

    /** Clears the borrowed loader interface before plugin retirement. */
    static void Shutdown();

    /** Classifies a current, initialized gameplay world and validates authority ownership. */
    static GameplayAuthorityMode ReadMode(SDK::UWorld* world);

    /** Starts a new transient gameplay-world readiness epoch before save or world initialization. */
    static void BeginWorldLoad(SDK::UWorld* world);

    /** Publishes readiness after the loader reports native experience initialization complete. */
    static void MarkWorldExperienceReady(SDK::UWorld* world);

    /** Invalidates readiness before the matching gameplay world tears down. */
    static void EndWorldLoad(SDK::UWorld* world);

    /** Confirms the current world reached the loader's experience-ready boundary. */
    static bool IsWorldExperienceReady(SDK::UWorld* world);

    /** Allows Replay gameplay mutations in supported standalone and listen-host worlds. */
    static bool AllowsGameplayMutation(SDK::UWorld* world);

    /** Confirms a world is the loader's current game-thread world without requiring experience readiness. */
    static bool IsCurrentGameThreadWorld(SDK::UWorld* world);

    /** Resolves the actor's actual owning world through its level's qualified mapped field. */
    static SDK::UWorld* ActorOwningWorld(const SDK::AActor* actor);

    /** Confirms a native actor is owned by the supplied world. */
    static bool IsActorInWorld(const SDK::AActor* actor, SDK::UWorld* world);

private:
    /** Confirms the authoritative GameMode and GameState belong to this world. */
    static bool HasAuthoritativeGameModePair(SDK::UWorld* world);

    static IPluginSelf* _self;
    static SDK::UWorld* _readinessWorld;
    static std::uint64_t _readinessIdentity;
    static bool _experienceReady;
};
}
