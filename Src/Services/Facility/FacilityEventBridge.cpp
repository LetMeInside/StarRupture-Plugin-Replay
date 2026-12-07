/** Routes the existing loader callbacks without retaining actor references. */
#include "FacilityEventBridge.h"

#include <cstdio>

#include "Facilities/FacilityDefinition.h"
#include "Facilities/FacilityRegistry.h"
#include "Services/Presentation/CompletionPresentation.h"
#include "Services/Facility/FacilityInspection.h"
#ifdef MODLOADER_CLIENT_BUILD
#include "Facilities/FE1/FE1VacancyOccupancyProvider.h"
#include "Facilities/FE1/FE1Progression.h"
#include "Native/NativeApi.h"
#endif
#include "Services/Facility/FacilityRuntimeState.h"
#include "Services/Facility/FacilityVacancyLifecycle.h"
#include "Services/GameplayAuthorityService.h"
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

#ifdef MODLOADER_CLIENT_BUILD
    if (_self->hooks->Players == nullptr
        || _self->hooks->Players->RegisterOnPlayerJoined == nullptr
        || _self->hooks->Players->RegisterOnPlayerLeft == nullptr)
    {
        Shutdown();
        return false;
    }
#endif

    if (_self->hooks->Engine != nullptr)
    {
        _self->hooks->Engine->RegisterOnTick(HandleEngineTick);
    }

    LOG_INFO("Replay: controlled ordinary-spawner proof armed for one eligible loaded world");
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
#ifdef MODLOADER_CLIENT_BUILD
#endif
    GameplayAuthorityService::EndWorldLoad(world);
    CompletionPresentation::ClearWorld(world);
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
    CompletionPresentation::ClearForSaveLoad();
    SDK::UWorld* world = FacilityInspection::CurrentWorld(Instance()._self);
    GameplayAuthorityService::BeginWorldLoad(world);
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        FacilityVacancyLifecycle::BeginWorld(facility->RuntimeState(), world);
        facility->OnSaveLoaded();
    }
}

/** Dispatches the bounded observers and leaves the deadline scheduler as a separate step. */
void FacilityEventBridge::HandleEngineTick(float deltaSeconds)
{
    (void)deltaSeconds;
    IPluginSelf* self = Instance()._self;
    if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
        || self->hooks->Engine->IsGameThread == nullptr || !self->hooks->Engine->IsGameThread())
    {
        return;
    }

    SDK::UWorld* world = FacilityInspection::CurrentWorld(self);
#ifdef MODLOADER_CLIENT_BUILD
    FE1VacancyOccupancyProvider::ObserveTick(world);
    FE1Progression::ValidatePendingLocalCompletion(world);
    FE1Progression::ObserveResetCellResidency(world);
#endif

    ProcessArmedDeadlines(world);
}

/** Reads the native clock only when at least one facility deadline is armed. */
void FacilityEventBridge::ProcessArmedDeadlines(SDK::UWorld* world)
{
    if (world == nullptr)
    {
        return;
    }

    const auto facilities = FacilityRegistry::Definitions();
    bool deadlineArmed = false;
    for (const FacilityDefinition* facility : facilities)
    {
        if (facility->RuntimeState().VacancyDeadlineArmed)
        {
            deadlineArmed = true;
            break;
        }
    }
    if (!deadlineArmed)
    {
        return;
    }

#ifdef MODLOADER_CLIENT_BUILD
    const double gameplaySeconds = NativeApi::Functions().GetGameplayTimeSeconds(world);
#else
    const double gameplaySeconds = 0.0;
#endif
    for (const FacilityDefinition* facility : facilities)
    {
        VacancyDeadlineTicket ticket{};
        if (FacilityVacancyLifecycle::ConsumeExpiredDeadline(facility->RuntimeState(),
            world, gameplaySeconds, &ticket))
        {
            facility->OnVacancyDeadline(ticket);
        }
    }
}

/** Consumes the matching save-load request after experience initialization. */
void FacilityEventBridge::HandleExperienceLoadComplete()
{
    SDK::UWorld* world = FacilityInspection::CurrentWorld(Instance()._self);
    GameplayAuthorityService::MarkWorldExperienceReady(world);
#ifdef MODLOADER_CLIENT_BUILD
    FE1VacancyOccupancyProvider::NotifyExperienceReady(world);
#endif
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        facility->OnExperienceReady();
    }
}

}
