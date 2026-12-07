/** Routes the existing loader callbacks without retaining actor references. */
#include "FacilityEventBridge.h"

#include <cstdio>

#include "Facilities/FacilityDefinition.h"
#include "Facilities/FacilityRegistry.h"
#include "Services/Presentation/CompletionPresentation.h"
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
    LogWorldBoundary("world BeginPlay=%s", world != nullptr ? world->GetName().c_str() : "<null>");
}

/** Records world teardown before its pointer can outlive the callback. */
void FacilityEventBridge::HandleWorldEndPlay(SDK::UWorld* world, const char* worldName)
{
    CompletionPresentation::ClearWorld(world);
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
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
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        facility->OnSaveLoaded();
    }
}

/** Consumes the matching save-load request after experience initialization. */
void FacilityEventBridge::HandleExperienceLoadComplete()
{
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        facility->OnExperienceReady();
    }
}

}
