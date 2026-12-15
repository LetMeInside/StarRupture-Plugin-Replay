/** Routes the existing loader callbacks without retaining actor references. */
#include "FacilityEventBridge.h"

#include <cmath>
#include <cstdio>

#include "Facilities/FacilityDefinition.h"
#include "Config/Config.h"
#include "Facilities/FacilityRegistry.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/GameplayCompletionService.h"
#include "Facilities/FE1/FE1VacancyOccupancyProvider.h"
#include "Facilities/FE1/FE1Progression.h"
#include "Native/NativeApi.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include "Services/Facility/FacilityVacancyLifecycle.h"
#include "Services/GameplayAuthorityService.h"
#include "Services/Presentation/CompletionPresentationNetwork.h"
#include "Services/Gameplay/PlayerRestorationService.h"
#include "plugin_helpers.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
/** Returns the singleton used by ModLoader's C-style lifecycle callbacks. */
FacilityEventBridge& FacilityEventBridge::Instance()
{
    static FacilityEventBridge bridge;
    return bridge;
}

/** Registers read-only actor and world lifecycle notifications. */
bool FacilityEventBridge::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr)
    {
        return false;
    }

    _self = self;
    _observationElapsedSeconds = 1.0;
    if (_self->hooks->Actors != nullptr)
    {
        _self->hooks->Actors->RegisterOnActorBeginPlay(HandleActorBeginPlay);
    }

    if (_self->hooks->World != nullptr)
    {
        _self->hooks->World->RegisterOnWorldBeginPlay(HandleWorldBeginPlay);
        _self->hooks->World->RegisterOnBeforeWorldEndPlay(HandleWorldEndPlay);
        _self->hooks->World->RegisterOnSaveLoaded(HandleSaveLoaded);
        _self->hooks->World->RegisterOnExperienceLoadComplete(HandleExperienceLoadComplete);
    }

    if (_self->hooks->Players == nullptr
        || _self->hooks->Players->RegisterOnPlayerJoined == nullptr
        || _self->hooks->Players->RegisterOnPlayerLeft == nullptr)
    {
        Shutdown();
        return false;
    }

    if (_self->hooks->Engine != nullptr)
    {
        _self->hooks->Engine->RegisterOnTick(HandleEngineTick);
    }

    LOG_INFO("Replay: facility lifecycle callbacks registered");
    return true;
}

/** Unregisters callback entry points before clearing the live plugin interface. */
void FacilityEventBridge::Shutdown()
{
    if (_self != nullptr && _self->hooks != nullptr)
    {
        if (_self->hooks->Actors != nullptr)
        {
            _self->hooks->Actors->UnregisterOnActorBeginPlay(HandleActorBeginPlay);
        }

        if (_self->hooks->World != nullptr)
        {
            _self->hooks->World->UnregisterOnWorldBeginPlay(HandleWorldBeginPlay);
            _self->hooks->World->UnregisterOnBeforeWorldEndPlay(HandleWorldEndPlay);
            _self->hooks->World->UnregisterOnSaveLoaded(HandleSaveLoaded);
            _self->hooks->World->UnregisterOnExperienceLoadComplete(HandleExperienceLoadComplete);
        }

        if (_self->hooks->Engine != nullptr)
        {
            _self->hooks->Engine->UnregisterOnTick(HandleEngineTick);
        }
    }

    _self = nullptr;
    _observationElapsedSeconds = 0.0;
}

/** Observes the actor at ModLoader's AActor::BeginPlay callback boundary. */
void FacilityEventBridge::HandleActorBeginPlay(void* actor)
{
    if (actor == nullptr)
    {
        return;
    }

    auto* nativeActor = static_cast<SDK::AActor*>(actor);
    IPluginSelf* self = Instance()._self;
    if (self == nullptr || self->hooks == nullptr || nativeActor->Class == nullptr)
    {
        return;
    }

    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        facility->ObserveActor(self, nativeActor);
    }
}

/** Records the world entry boundary without enumerating actors. */
void FacilityEventBridge::HandleWorldBeginPlay(SDK::UWorld* world)
{
    Instance().RequestImmediateObservation();
    GameplayAuthorityService::BeginWorldLoad(world);
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        FacilityVacancyLifecycle::BeginWorld(facility->RuntimeState(), world);
    }
    LogWorldBoundary("world BeginPlay=%s", world != nullptr ? world->GetName().c_str() : "<null>");
}

/** Records world teardown before its pointer can outlive the callback. */
void FacilityEventBridge::HandleWorldEndPlay(SDK::UWorld* world, const char* worldName)
{
    Instance().RequestImmediateObservation();
    CompletionPresentationNetwork::EndSession(world);
    FE1VacancyOccupancyProvider::NotifyWorldEnding(world);
    GameplayAuthorityService::EndWorldLoad(world);
    GameplayCompletionService::ClearWorld(world);
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        FacilityVacancyLifecycle::EndWorld(facility->RuntimeState(), world);
        facility->OnWorldEnding(world);
    }
    LogWorldBoundary("world EndPlay=%s", worldName != nullptr ? worldName : "<unknown>");
}

void FacilityEventBridge::LogWorldBoundary(const char* format, const char* worldName)
{
    char line[1024] = {};
    std::snprintf(line, sizeof(line), format, worldName);
    LOG_INFO("Replay: %s", line);
}

/** Marks the save-loaded world for completed-save admission after experience initialization. */
void FacilityEventBridge::HandleSaveLoaded()
{
    Instance().RequestImmediateObservation();
    CompletionPresentationNetwork::EndSession(nullptr);
    GameplayCompletionService::ClearForSaveLoad();
    SDK::UWorld* world = FacilityInspection::CurrentWorld(Instance()._self);
    GameplayAuthorityService::BeginWorldLoad(world);
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        FacilityVacancyLifecycle::BeginWorld(facility->RuntimeState(), world);
        facility->OnSaveLoaded();
    }
}

/** Samples facility observations once per interval, then advances the unchanged gameplay-clock cooldown. */
void FacilityEventBridge::HandleEngineTick(float deltaSeconds)
{
    FacilityEventBridge& bridge = Instance();
    IPluginSelf* self = bridge._self;
    if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
        || self->hooks->Engine->IsGameThread == nullptr || !self->hooks->Engine->IsGameThread())
    {
        return;
    }

#ifdef _DEBUG
    SDK::UWorld* debugWorld = FacilityInspection::CurrentWorld(self);
    PlayerRestorationService::ObservePendingDebug(debugWorld);
#endif

    SDK::UWorld* world = FacilityInspection::CurrentWorld(self);
    if (ReplayConfig::Refresh(self))
    {
        const auto classification = ReplayConfig::IsEnabled()
            ? FE1Progression::ReadPlaythroughClassification(world)
            : CompletionMessageClassification::Unknown;
        CompletionPresentationNetwork::PublishConfigurationState(world, classification);
        if (ReplayConfig::IsEnabled())
        {
            FE1Progression::StartPendingSaveLoadRearm();
        }
        LOG_INFO("Replay: Enabled = %s", ReplayConfig::IsEnabled() ? "true" : "false");
    }
    CompletionPresentationNetwork::ObserveConnectionState(world,
        GameplayAuthorityService::ReadMode(world));

    if (!bridge.ShouldRunBoundedObservations(deltaSeconds))
    {
        return;
    }

    PlayerRestorationService::ObserveFacilityDestinations(world);
    FE1VacancyOccupancyProvider::ObserveTick(world);
    FE1Progression::ValidatePendingLocalCompletion(world);
    FE1Progression::ObserveResetCellResidency(world);

    ProcessRegenerationCooldowns(world);
}

/** Advances native cooldowns and dispatches at most one current admission opportunity. */
void FacilityEventBridge::ProcessRegenerationCooldowns(SDK::UWorld* world)
{
    if (world == nullptr)
    {
        return;
    }

    const auto facilities = FacilityRegistry::Definitions();
    bool cooldownArmed = false;
    for (const FacilityDefinition* facility : facilities)
    {
        if (facility->RuntimeState().RegenerationCooldownArmed)
        {
            cooldownArmed = true;
            break;
        }
    }
    if (cooldownArmed)
    {
        const double gameplaySeconds = NativeApi::Functions().GetGameplayTimeSeconds(world);
        for (const FacilityDefinition* facility : facilities)
        {
            FacilityVacancyLifecycle::AdvanceRegenerationCooldown(
                facility->RuntimeState(), world, gameplaySeconds);
        }
    }

    if (!ReplayConfig::IsEnabled())
    {
        return;
    }

    for (const FacilityDefinition* facility : facilities)
    {
        RegenerationCooldownTicket ticket{};
        if (FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
            facility->RuntimeState(), world, &ticket)
            && facility->OnRegenerationCooldownAdmission != nullptr)
        {
            facility->OnRegenerationCooldownAdmission(ticket);
        }
    }
}

/** Runs bounded observations at one-second engine-time intervals without changing cooldown time. */
bool FacilityEventBridge::ShouldRunBoundedObservations(float deltaSeconds)
{
    if (std::isfinite(deltaSeconds) && deltaSeconds > 0.0f)
    {
        _observationElapsedSeconds += deltaSeconds;
    }

    if (_observationElapsedSeconds < 1.0)
    {
        return false;
    }

    _observationElapsedSeconds = std::fmod(_observationElapsedSeconds, 1.0);
    return true;
}

/** Makes the next engine tick sample lifecycle changes immediately. */
void FacilityEventBridge::RequestImmediateObservation()
{
    _observationElapsedSeconds = 1.0;
}

/** Consumes the matching save-load request after experience initialization. */
void FacilityEventBridge::HandleExperienceLoadComplete()
{
    Instance().RequestImmediateObservation();
    SDK::UWorld* world = FacilityInspection::CurrentWorld(Instance()._self);
    GameplayAuthorityService::MarkWorldExperienceReady(world);
    const GameplayAuthorityMode mode = GameplayAuthorityService::ReadMode(world);
    const CompletionMessageClassification classification =
        FE1Progression::ReadPlaythroughClassification(world);
    CompletionPresentationNetwork::BeginSession(world, mode, classification);
    FE1VacancyOccupancyProvider::NotifyExperienceReady(world);
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        facility->OnExperienceReady();
    }
}

}
