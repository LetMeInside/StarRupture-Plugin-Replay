/** Implements bounded native inspection without retaining objects or requesting streaming. */
#include "Native/NativeApi.h"
#include "FacilityInspection.h"

#include <cstring>
#include <cstdint>
#include <type_traits>

#include "plugin_interface.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))

namespace Replay
{
/** Reads the outermost package identity through the supplied level's direct outer chain. */
bool FacilityInspection::GetLevelCellPackageName(SDK::ULevel* level,
    std::string* packageName)
{
    if (level == nullptr || packageName == nullptr)
    {
        return false;
    }

    SDK::UObject* outermost = level;
    while (outermost->Outer != nullptr)
    {
        outermost = outermost->Outer;
    }

    *packageName = outermost->Name.ToString();
    return !packageName->empty();
}

/** Validates a borrowed level pointer by membership before dereferencing it. */
bool FacilityInspection::IsLevelResidentInWorld(SDK::UWorld* world,
    SDK::ULevel* level)
{
    if (world == nullptr || level == nullptr)
    {
        return false;
    }

    for (SDK::ULevel* loadedLevel : (*NativeApi::Functions().Mapped.WorldLevels.In(world)))
    {
        if (loadedLevel == level)
        {
            return (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) == world;
        }
    }

    return false;
}

/** Checks only the world's bounded resident and visibility-transition level arrays. */
bool FacilityInspection::AreAuthoredCellsUnloaded(SDK::UWorld* world,
    bool (*isRelevantCell)(const SDK::FName& cellName))
{
    if (world == nullptr || isRelevantCell == nullptr)
    {
        return false;
    }

    const auto containsRelevantCell = [world, isRelevantCell](const auto& levels)
    {
        for (SDK::ULevel* level : levels)
        {
            if (level == nullptr || (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) != world)
            {
                return true;
            }

            SDK::UObject* outermost = level;
            while (outermost->Outer != nullptr)
            {
                outermost = outermost->Outer;
            }

            if (isRelevantCell(outermost->Name))
            {
                return true;
            }
        }

        return false;
    };

    return !containsRelevantCell((*NativeApi::Functions().Mapped.WorldLevels.In(world)))
        && !containsRelevantCell((*NativeApi::Functions().Mapped.WorldMakingVisibleLevels.In(world)))
        && !containsRelevantCell((*NativeApi::Functions().Mapped.WorldMakingInvisibleLevels.In(world)));
}

/** Checks a native base class using the supplied actor's reflected hierarchy only. */
bool FacilityInspection::IsActorClass(const SDK::AActor* actor, const char* className)
{
    if (actor == nullptr || actor->Class == nullptr || className == nullptr)
    {
        return false;
    }

    for (SDK::UStruct* currentClass = actor->Class; currentClass != nullptr;
        currentClass = currentClass->SuperStruct)
    {
        if (currentClass->GetName() == className)
        {
            return true;
        }
    }

    return false;
}

/** Captures the existing UObject serial without allocating one or walking the object array. */
bool FacilityInspection::TryCaptureWeakIdentity(const SDK::UObject* object,
    SDK::FWeakObjectPtr* identity)
{
    if (object == nullptr || identity == nullptr)
    {
        return false;
    }

    const std::int32_t objectIndex = object->Index;
    auto* objectArray = SDK::UObject::GObjects.GetTypedPtr();
    if (objectArray == nullptr || objectIndex < 0 || objectIndex >= objectArray->NumElements)
    {
        return false;
    }

    const std::int32_t chunkIndex = objectIndex / SDK::TUObjectArray::ElementsPerChunk;
    const std::int32_t itemIndex = objectIndex % SDK::TUObjectArray::ElementsPerChunk;
    if (chunkIndex >= objectArray->NumChunks)
    {
        return false;
    }

    SDK::FUObjectItem** chunks = objectArray->GetDecrytedObjPtr();
    if (chunks == nullptr || chunks[chunkIndex] == nullptr)
    {
        return false;
    }

    const SDK::FUObjectItem& item = chunks[chunkIndex][itemIndex];
    if (item.Object != object)
    {
        return false;
    }

    std::int32_t serialNumber = 0;
    std::memcpy(&serialNumber, item.Pad_8 + 8, sizeof(serialNumber));
    if (serialNumber == 0)
    {
        return false;
    }

    SDK::FWeakObjectPtr candidate{};
    candidate.ObjectIndex = objectIndex;
    candidate.ObjectSerialNumber = serialNumber;
    if (!NativeApi::Functions().FoundableWeakValid(&candidate))
    {
        return false;
    }

    *identity = candidate;
    return true;
}

/** Reads the SDK-declared SpawnerGuid from the supplied live native spawner. */
bool FacilityInspection::ReadSpawnerGuid(const SDK::ACrAISpawner* spawner,
    SDK::FGuid* spawnerGuid)
{
    if (spawner == nullptr || spawnerGuid == nullptr)
    {
        return false;
    }

    *spawnerGuid = REPLAY_MAPPED_VALUE(AiSpawnerGuid, spawner,
        decltype(SDK::ACrAISpawner::SpawnerGuid));
    const SDK::FGuid invalidGuid{};
    return !EqualGuid(*spawnerGuid, invalidGuid);
}

/** Compares a GUID key from the GameState map by its four native words. */
bool FacilityInspection::EqualGuid(const SDK::FGuid& left, const SDK::FGuid& right)
{
    return left.A == right.A && left.B == right.B && left.C == right.C && left.D == right.D;
}

/** Reads the current world only through ModLoader's supported SDK-global binding. */
SDK::UWorld* FacilityInspection::CurrentWorld(const IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
        || self->hooks->Engine->GetSdkGlobals == nullptr)
    {
        return nullptr;
    }

    const PluginSdkGlobals* globals = self->hooks->Engine->GetSdkGlobals();
    if (globals == nullptr || globals->structSize < sizeof(PluginSdkGlobals) || globals->gworld == 0)
    {
        return nullptr;
    }

    return *reinterpret_cast<SDK::UWorld* const*>(globals->gworld);
}

/** Reads a caller-selected actor GUID through ModLoader object properties. */
bool FacilityInspection::ReadActorGuid(IPluginSelf* self, SDK::AActor* actor,
    const char* propertyName, SDK::FGuid* guid)
{
    if (actor == nullptr || guid == nullptr || self == nullptr || self->hooks == nullptr
        || self->hooks->ObjectProperties == nullptr || !self->hooks->ObjectProperties->IsReady())
    {
        return false;
    }

    auto* properties = self->hooks->ObjectProperties;
    PluginPropertyHandle property = properties->FindPropertyOnObject(actor, propertyName);
    if (property == nullptr || properties->GetPropertySize(property) != sizeof(SDK::FGuid))
    {
        return false;
    }

    char structName[64]{};
    if (!properties->GetPropertyStructTypeName(property, structName, sizeof(structName))
        || std::strcmp(structName, "Guid") != 0)
    {
        return false;
    }

    void* rawGuid = properties->GetPropertyRawPtr(actor, property);
    if (rawGuid == nullptr)
    {
        return false;
    }

    *guid = *static_cast<const SDK::FGuid*>(rawGuid);
    return true;
}
}
