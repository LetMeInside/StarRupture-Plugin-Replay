/**
 * Restores loot through the authoritative Mass inventory and native item operations.
 * CL-130045 bindings are resolved through ModLoader before staging any inventory.
 */
#include "FoundableRegeneration.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Loot/LemSelection.h"
#include "Native/NativeApi.h"

#include <algorithm>
#include <new>
#include <string>
#include <type_traits>

#include "plugin_interface.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "AuItems_classes.hpp"
#include "Chimera_classes.hpp"
#include "Chimera_parameters.hpp"
#include "ChimeraMassCommon_classes.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#include "MassActors_structs.hpp"
#include "BP_Foundable_Base_parameters.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))

namespace Replay
{
/** Implements inventory staging and identity checks using the existing native API. */
struct FoundableRegeneration::Native
{
    using Storage = SDK::FCrItemsStorageContainer;
    using Entity = SDK::FMassEntityHandle;
    using OwnershipMap = SDK::TMap<SDK::FCrMassPersistentEntityID, SDK::FCrFoundableEntitySpawnData>;
    using ExecutedSet = SDK::TSet<SDK::FGuid>;

    /** Compares a native GUID to the four authored spawner words. */
    static bool Matches(const SDK::FGuid& guid, const std::array<std::uint32_t, 4>& words)
    {
        return std::array<std::uint32_t, 4>{static_cast<uint32_t>(guid.A), static_cast<uint32_t>(guid.B),
            static_cast<uint32_t>(guid.C), static_cast<uint32_t>(guid.D)} == words;
    }

    /** Compares Mass handles using both the entity index and its serial number. */
    static bool SameHandle(const Entity& first, const Entity& second)
    {
        return first.Index == second.Index && first.SerialNumber == second.SerialNumber;
    }

    /** Compares the durable ID and ignores the transient handle cache in the key. */
    static bool SamePersistentId(const SDK::FCrMassPersistentEntityID& first,
        const SDK::FCrMassPersistentEntityID& second)
    {
        return REPLAY_MAPPED_VALUE(PersistentEntityId, &first,
            decltype(SDK::FCrMassPersistentEntityID::ID))
            == REPLAY_MAPPED_VALUE(PersistentEntityId, &second,
                decltype(SDK::FCrMassPersistentEntityID::ID));
    }

    /** Tests whether a native item ID contains a generated identity. */
    static bool HasItemId(const SDK::FAuItemId& itemId)
    {
        const auto& guid = REPLAY_MAPPED_VALUE(ItemIdHandle, &itemId,
            decltype(SDK::FAuItemId::Handle));
        return guid.A != 0 || guid.B != 0 || guid.C != 0 || guid.D != 0;
    }

    /** Resolves and validates an item definition CDO against its generated item class. */
    static SDK::UAuItemDataBase* GetItemDefault(SDK::UClass* itemClass, SDK::UClass* base)
    {
        if (!itemClass || !itemClass->IsSubclassOf(base))
        {
            return nullptr;
        }
        auto* object = itemClass->ClassDefaultObject;
        return object && object->Class == itemClass ? static_cast<SDK::UAuItemDataBase*>(object) : nullptr;
    }


    /** Loads only the package named by an authored item path and returns its generated class. */
    static SDK::UClass* LoadItemClass(const wchar_t* path, SDK::UClass* classClass)
    {
        const std::wstring objectPath(path);
        const auto separator = objectPath.find_last_of(L'.');
        const auto packagePath = objectPath.substr(0, separator);
        auto* package = NativeApi::AssetLookup().FindPackageByName(nullptr, packagePath.c_str());
        if (package)
        {
            NativeApi::AssetLookup().FullyLoadPackage(package);
        }
        else
        {
            package = NativeApi::AssetLookup().LoadItemPackage(nullptr, packagePath.c_str(), 0, nullptr, nullptr);
        }
        return package ? static_cast<SDK::UClass*>(NativeApi::AssetLookup().FindObjectByName(
            classClass, package, path + separator + 1, false)) : nullptr;
    }

    /** Checks whether a serializer belongs to an actor representation that may still be in use. */
    static bool HasResidentRepresentation(const void* manager, Entity entity,
        const SDK::UScriptStruct* actorType, const Storage& storage,
        bool* storageOwnerValid, bool* actorRepresentationValid)
    {
        const auto* actor = static_cast<const SDK::FMassActorFragment*>(NativeApi::Functions().FoundableFragment(manager, entity, actorType));
        const bool ownerValid = NativeApi::Functions().FoundableWeakValid(&storage.Owner);
        const bool actorValid = actor != nullptr
            && NativeApi::Functions().FoundableWeakValid(&REPLAY_MAPPED_VALUE(
                MassActorFragmentActor, actor, decltype(SDK::FMassActorFragment::Actor)));
        if (storageOwnerValid != nullptr)
        {
            *storageOwnerValid = ownerValid;
        }
        if (actorRepresentationValid != nullptr)
        {
            *actorRepresentationValid = actorValid;
        }

        return ownerValid || actorValid;
    }

    /** Resolves the exact blocked inventory and its native weak-reference check inputs. */
    static bool ResolveResidentStorage(SDK::UWorld* world,
        const std::array<std::uint32_t, 4>& spawnerGuid, std::uint32_t persistentId,
        bool usesInputContainer, void** entityManager,
        const SDK::UScriptStruct** actorType, const Storage** storage, Entity* targetEntity)
    {
        if (world == nullptr || persistentId == 0
            || entityManager == nullptr || actorType == nullptr || storage == nullptr
            || targetEntity == nullptr
            || NativeApi::AssetLookup().FindObjectByName == nullptr)
        {
            return false;
        }

        auto* ids = NativeApi::Functions().FoundableGetIds(world);
        auto* subsystem = NativeApi::Functions().GetMassEntitySubsystem(world);
        static SDK::UScriptStruct* foundableType = nullptr;
        static SDK::UScriptStruct* inventoryType = nullptr;
        static SDK::UScriptStruct* resolvedActorType = nullptr;
        if (foundableType == nullptr)
        {
            foundableType = NativeApi::Functions().FoundableFragmentType();
        }
        if (inventoryType == nullptr)
        {
            inventoryType = NativeApi::Functions().FoundableInventoryType();
        }
        if (resolvedActorType == nullptr)
        {
            resolvedActorType = static_cast<SDK::UScriptStruct*>(
                NativeApi::AssetLookup().FindObjectByName(nullptr, nullptr,
                    L"/Script/MassActors.MassActorFragment", false));
        }
        if (ids == nullptr || subsystem == nullptr || foundableType == nullptr
            || inventoryType == nullptr || resolvedActorType == nullptr)
        {
            return false;
        }

        const auto* managerField = reinterpret_cast<const void*>(
            reinterpret_cast<const std::uint8_t*>(subsystem)
            + NativeApi::Functions().MassEntityManager.Offset);
        *entityManager = *static_cast<void* const*>(managerField);
        if (*entityManager == nullptr)
        {
            return false;
        }

        SDK::FCrMassPersistentEntityID persistentKey{};
        REPLAY_MAPPED_VALUE(PersistentEntityId, &persistentKey,
            decltype(SDK::FCrMassPersistentEntityID::ID)) = persistentId;
        auto& idHandleMap = REPLAY_MAPPED_VALUE(PersistentIdMap, ids,
            decltype(SDK::UCrMassPersistentIDSubsystem::IDHandleMap));
        auto persistentEntry = idHandleMap.Find(persistentKey, SamePersistentId);
        if (persistentEntry == end(idHandleMap))
        {
            return false;
        }

        if (!ResolveHandle(*ids, (*persistentEntry).Key(), (*persistentEntry).Value(),
            *entityManager, *targetEntity))
        {
            return false;
        }

        const auto* foundable = static_cast<const SDK::FCrMassFoundableFragment*>(
            NativeApi::Functions().FoundableFragment(*entityManager, *targetEntity, foundableType));
        auto* inventory = static_cast<SDK::FCrInventoryFragment*>(
            NativeApi::Functions().FoundableFragment(*entityManager, *targetEntity, inventoryType));
        if (foundable == nullptr || inventory == nullptr
            || !Matches(REPLAY_MAPPED_VALUE(FoundableSpawnerGuid, foundable,
                decltype(SDK::FCrMassFoundableFragment::OwningSpawnerGuid)), spawnerGuid))
        {
            return false;
        }

        *actorType = resolvedActorType;
        *storage = usesInputContainer
            ? &REPLAY_MAPPED_VALUE(InventoryInput, inventory,
                decltype(SDK::FCrInventoryFragment::InputInventoryContainer))
            : &REPLAY_MAPPED_VALUE(InventoryMain, inventory,
                decltype(SDK::FCrInventoryFragment::MainInventoryContainer));
        return true;
    }

    /** Resolves the FE1 reward inventory by its authored GUID and persistent Mass identity. */
    static bool ResolveReplayRewardStorage(SDK::UWorld* world,
        const std::array<std::uint32_t, 4>& rewardGuid, Storage** storage,
        void** entityManager, const SDK::UScriptStruct** actorType, Entity* entity,
        std::uint32_t* persistentId, bool* usesInputContainer)
    {
        auto* save = world != nullptr ? NativeApi::Functions().GetMassSaveSubsystem(world) : nullptr;
        if (save == nullptr || storage == nullptr || entityManager == nullptr
            || actorType == nullptr || entity == nullptr || persistentId == nullptr
            || usesInputContainer == nullptr)
        {
            return false;
        }

        const auto* saveBytes = reinterpret_cast<const std::byte*>(save);
        const auto& owners = *reinterpret_cast<const OwnershipMap*>(
            saveBytes + NativeApi::Functions().FoundableOwnership.Offset);
        *persistentId = 0;
        *usesInputContainer = false;
        if (!FindRewardPersistentId(owners, rewardGuid, persistentId))
        {
            return false;
        }

        const Storage* inputStorage = nullptr;
        const SDK::UScriptStruct* resolvedActorType = nullptr;
        if (ResolveResidentStorage(world, rewardGuid, *persistentId, true,
            entityManager, &resolvedActorType, &inputStorage, entity)
            && REPLAY_MAPPED_VALUE(StorageItems, inputStorage,
                decltype(SDK::FCrItemsStorageContainer::Items)).Num() > 0)
        {
            *storage = const_cast<Storage*>(inputStorage);
            *actorType = resolvedActorType;
            *usesInputContainer = true;
            return true;
        }

        const Storage* resolvedStorage = nullptr;
        if (!ResolveResidentStorage(world, rewardGuid, *persistentId, false,
            entityManager, &resolvedActorType, &resolvedStorage, entity))
        {
            return false;
        }
        *storage = const_cast<Storage*>(resolvedStorage);
        *actorType = resolvedActorType;
        return true;
    }

    /** Finds the unique persistent Mass identity assigned to the authored reward placement. */
    static bool FindRewardPersistentId(const OwnershipMap& owners,
        const std::array<std::uint32_t, 4>& rewardGuid, std::uint32_t* persistentId)
    {
        if (persistentId == nullptr)
        {
            return false;
        }

        *persistentId = 0;
        for (const auto& entry : owners)
        {
            if (!Matches(REPLAY_MAPPED_VALUE(FoundableSpawnDataSpawnerGuid,
                &entry.Value(),
                decltype(SDK::FCrFoundableEntitySpawnData::OwningSpawnerGuid)), rewardGuid))
            {
                continue;
            }
            if (*persistentId != 0)
            {
                return false;
            }
            *persistentId = REPLAY_MAPPED_VALUE(PersistentEntityId, &entry.Key(),
                decltype(SDK::FCrMassPersistentEntityID::ID));
        }

        return *persistentId != 0;
    }

    /** Checks whether a storage component owns the selected inventory on this exact Mass entity. */
    static bool IsMatchingRewardStorageComponent(
        const SDK::UCrBuildingItemStorageComponent* storageComponent, Entity entity,
        bool usesInputContainer)
    {
        if (storageComponent == nullptr || storageComponent->Class == nullptr
            || storageComponent->Class->GetName() != "CrBuildingItemStorageComponent")
        {
            return false;
        }

        using StorageType = SDK::ECrBuildingItemStorageType;
        const auto inventoryType = REPLAY_MAPPED_VALUE(InventoryType, storageComponent,
            decltype(SDK::UCrBuildingItemStorageComponent::InventoryType));
        // The native inventory view maps Drone to Input and DroppedItems to Main.
        const bool matchesInventory = usesInputContainer
            ? inventoryType == StorageType::Input || inventoryType == StorageType::Drone
            : inventoryType == StorageType::Main || inventoryType == StorageType::DroppedItems;
        const auto* massActorComponent = REPLAY_MAPPED_VALUE(BuildingMassActorComponent,
            storageComponent, decltype(SDK::UCrBuildingItemStorageComponent::MassActorComponent));
        return matchesInventory
            && massActorComponent != nullptr
            && SameHandle(REPLAY_MAPPED_VALUE(MassEntityHandle,
                massActorComponent,
                decltype(SDK::UCrMassActorComponent::EntityHandle)), entity);
    }

    /** Confirms the reward Blueprint represents the selected native storage and Mass entity. */
    static bool IsMatchingRewardActor(SDK::AActor* actor, Entity entity,
        const SDK::UCrBuildingItemStorageComponent* storageComponent, bool usesInputContainer)
    {
        if (actor == nullptr || actor->Class == nullptr
            || actor->Class->GetName() != "BP_Foundable_RewardLootbox_C"
            || !IsMatchingRewardStorageComponent(storageComponent, entity, usesInputContainer))
        {
            return false;
        }

        auto* storageActor = static_cast<SDK::ACrStorageAsBuilding*>(actor);
        const auto* massActorComponent = REPLAY_MAPPED_VALUE(BuildingMassActorComponent,
            storageActor, decltype(SDK::UCrBuildingItemStorageComponent::MassActorComponent));
        return storageActor->Storage == storageComponent
            && massActorComponent != nullptr
            && SameHandle(REPLAY_MAPPED_VALUE(MassEntityHandle,
                massActorComponent,
                decltype(SDK::UCrMassActorComponent::EntityHandle)), entity);
    }

    /** Resolves a resident reward actor through the selected container's validated weak storage owner. */
    static SDK::AActor* ResolveActorThroughStorageOwner(
        const Storage& storage, Entity entity, bool usesInputContainer,
        const char** resolutionStatus)
    {
        if (resolutionStatus != nullptr)
        {
            *resolutionStatus = "reward storage owner weak reference invalid";
        }

        if (NativeApi::Functions().FoundableWeakValid(&storage.Owner))
        {
            auto* storageComponent = storage.Owner.Get();
            if (IsMatchingRewardStorageComponent(storageComponent, entity, usesInputContainer))
            {
                auto* ownerActor = storageComponent->GetOwner();
                if (IsMatchingRewardActor(ownerActor, entity, storageComponent, usesInputContainer))
                {
                    if (resolutionStatus != nullptr)
                    {
                        *resolutionStatus = "resident reward actor resolved through storage Owner";
                    }
                    return ownerActor;
                }
                if (resolutionStatus != nullptr)
                {
                    *resolutionStatus = "storage Owner component has no matching reward actor";
                }
            }
            else if (resolutionStatus != nullptr)
            {
                *resolutionStatus = "storage Owner component does not match selected inventory and Mass entity";
            }
        }

        return nullptr;
    }

    /** Resolves a matching reward actor from the entity's MassActorFragment when its Owner path is unavailable. */
    static SDK::AActor* ResolveActorThroughMassFragment(void* entityManager, Entity entity,
        const SDK::UScriptStruct* actorType, bool usesInputContainer,
        const char** resolutionStatus)
    {
        if (entityManager == nullptr || actorType == nullptr)
        {
            if (resolutionStatus != nullptr)
            {
                *resolutionStatus = "Mass actor fragment lookup unavailable";
            }
            return nullptr;
        }

        const auto* actorFragment = static_cast<const SDK::FMassActorFragment*>(
            NativeApi::Functions().FoundableFragment(entityManager, entity, actorType));
        if (actorFragment == nullptr)
        {
            if (resolutionStatus != nullptr)
            {
                *resolutionStatus = "MassActorFragment missing";
            }
            return nullptr;
        }
        auto& weakActor = REPLAY_MAPPED_VALUE(MassActorFragmentActor,
            actorFragment, decltype(SDK::FMassActorFragment::Actor));
        if (!NativeApi::Functions().FoundableWeakValid(&weakActor))
        {
            if (resolutionStatus != nullptr)
            {
                *resolutionStatus = "MassActorFragment weak actor reference invalid";
            }
            return nullptr;
        }

        auto* fragmentActor = weakActor.Get();
        if (fragmentActor != nullptr && fragmentActor->Class != nullptr
            && fragmentActor->Class->GetName() == "BP_Foundable_RewardLootbox_C")
        {
            auto* storageActor = static_cast<SDK::ACrStorageAsBuilding*>(fragmentActor);
            if (IsMatchingRewardActor(fragmentActor, entity, storageActor->Storage, usesInputContainer))
            {
                if (resolutionStatus != nullptr)
                {
                    *resolutionStatus = "resident reward actor resolved through MassActorFragment";
                }
                return fragmentActor;
            }
        }

        if (resolutionStatus != nullptr)
        {
            *resolutionStatus = "MassActorFragment did not resolve the matching reward actor";
        }
        return nullptr;
    }

    /** Resolves the exact reward representation from its storage owner or matching Mass actor fragment. */
    static SDK::AActor* ResolveResidentActor(void* entityManager, Entity entity,
        const SDK::UScriptStruct* actorType, const Storage& storage,
        bool usesInputContainer, const char** ownerResolutionStatus,
        const char** fragmentResolutionStatus)
    {
        SDK::AActor* actor = ResolveActorThroughStorageOwner(
            storage, entity, usesInputContainer, ownerResolutionStatus);
        if (actor != nullptr)
        {
            if (fragmentResolutionStatus != nullptr)
            {
                *fragmentResolutionStatus = "not queried; storage Owner resolved the reward actor";
            }
            return actor;
        }

        return ResolveActorThroughMassFragment(entityManager, entity, actorType,
            usesInputContainer, fragmentResolutionStatus);
    }

    /** Replays the foundable Blueprint's native occupancy refresh pair on its resident representation. */
    static bool RefreshRewardVisualState(IPluginSelf* self, SDK::AActor* actor,
        std::uint32_t persistentId, const char* inventoryName, const Storage& live,
        std::uint32_t participantCount,
        std::uint32_t insertedLems, std::uint32_t insertedWarbonds,
        std::int32_t warbondMaxStack, const Entity& entity)
    {
#ifndef _DEBUG
        (void)persistentId;
        (void)inventoryName;
        (void)live;
        (void)participantCount;
        (void)insertedLems;
        (void)insertedWarbonds;
        (void)warbondMaxStack;
        (void)entity;
#endif
        if (actor == nullptr || actor->Class == nullptr)
        {
#ifdef _DEBUG
            self->logger->Warn(self,
                "Replay: reward crate visual refresh skipped reason = resident actor or actor class unavailable");
#endif
            return false;
        }

        SDK::UFunction* visibilityFunction = actor->Class->GetFunction(
            "BP_Foundable_Base_C", "UpdateFoundableVisibilityForStorageState");
        SDK::UFunction* materialsFunction = actor->Class->GetFunction(
            "BP_Foundable_Base_C", "UpdateMaterialsForStorageState");
#ifdef _DEBUG
        SDK::UFunction* occupancyFunction = LogRewardVisualReceiver(
            self, actor, persistentId, entity, visibilityFunction, materialsFunction);
#endif
        if (!NativeApi::VerifyBlueprintInput(visibilityFunction, NativeApi::BlueprintInputLayout::NativeBoolean)
            || !NativeApi::VerifyBlueprintInput(materialsFunction, NativeApi::BlueprintInputLayout::NoParameters))
        {
#ifdef _DEBUG
            self->logger->Warn(self,
                "Replay: reward crate visual refresh skipped reason = reflected refresh layout unavailable, visibility = %s, materials = %s",
                visibilityFunction != nullptr ? "resolved" : "unresolved",
                materialsFunction != nullptr ? "resolved" : "unresolved");
#endif
            return false;
        }

        const bool dispatched = DispatchRewardVisualRefresh(self, actor, visibilityFunction,
            materialsFunction
#ifdef _DEBUG
            , occupancyFunction, persistentId, inventoryName, live, participantCount,
            insertedLems, insertedWarbonds, warbondMaxStack
#endif
        );
#ifdef _DEBUG
        (void)entity;
#endif
        return dispatched;
    }

#ifdef _DEBUG
    /** Records whether the resident object is the expected reward crate and its native storage links. */
    static SDK::UFunction* LogRewardVisualReceiver(IPluginSelf* self,
        SDK::AActor* actor, std::uint32_t persistentId, const Entity& entity,
        SDK::UFunction* visibilityFunction, SDK::UFunction* materialsFunction)
    {
        auto* classClass = static_cast<SDK::UClass*>(NativeApi::AssetLookup().FindObjectByName(
            nullptr, nullptr, L"/Script/CoreUObject.Class", false));
        auto* storageBaseClass = classClass != nullptr ? static_cast<SDK::UClass*>(
            NativeApi::AssetLookup().FindObjectByName(classClass, nullptr,
                L"/Script/Chimera.CrStorageAsBuilding", false)) : nullptr;
        const bool storageActorCompatible = storageBaseClass != nullptr
            && actor->Class->IsSubclassOf(storageBaseClass);
        const bool expectedRewardClass = actor->Class->GetName() == "BP_Foundable_RewardLootbox_C";
        SDK::ACrStorageAsBuilding* storageActor = storageActorCompatible
            ? static_cast<SDK::ACrStorageAsBuilding*>(actor) : nullptr;
        SDK::UCrBuildingItemStorageComponent* storageComponent = storageActor != nullptr
            ? storageActor->Storage : nullptr;
        SDK::UCrMassActorComponent* actorMassComponent = storageActor != nullptr
            ? REPLAY_MAPPED_VALUE(BuildingMassActorComponent, storageActor,
                decltype(SDK::UCrBuildingItemStorageComponent::MassActorComponent)) : nullptr;
        SDK::UCrMassActorComponent* storageMassComponent = storageComponent != nullptr
            ? REPLAY_MAPPED_VALUE(BuildingMassActorComponent, storageComponent,
                decltype(SDK::UCrBuildingItemStorageComponent::MassActorComponent)) : nullptr;
        SDK::UFunction* occupancyFunction = storageActorCompatible
            ? actor->Class->GetFunction("CrStorageAsBuilding", "IsStorageEmpty") : nullptr;
        const bool actorMassEntityMatches = actorMassComponent != nullptr
            && REPLAY_MAPPED_VALUE(MassEntityHandle, actorMassComponent,
                decltype(SDK::UCrMassActorComponent::EntityHandle)).Index == entity.Index
            && REPLAY_MAPPED_VALUE(MassEntityHandle, actorMassComponent,
                decltype(SDK::UCrMassActorComponent::EntityHandle)).SerialNumber == entity.SerialNumber;
        const bool storageMassEntityMatches = storageMassComponent != nullptr
            && REPLAY_MAPPED_VALUE(MassEntityHandle, storageMassComponent,
                decltype(SDK::UCrMassActorComponent::EntityHandle)).Index == entity.Index
            && REPLAY_MAPPED_VALUE(MassEntityHandle, storageMassComponent,
                decltype(SDK::UCrMassActorComponent::EntityHandle)).SerialNumber == entity.SerialNumber;
        LogRewardVisualReceiverIdentity(self, actor, persistentId, entity,
            expectedRewardClass, storageActorCompatible, storageComponent,
            actorMassComponent, actorMassEntityMatches, storageMassComponent,
            storageMassEntityMatches, visibilityFunction, materialsFunction,
            occupancyFunction);
        LogNativeOccupancyQuery(self, actor, occupancyFunction, "before visibility");
        return occupancyFunction;
    }

    /** Emits object identities and function lookup outcomes for the selected actor. */
    static void LogRewardVisualReceiverIdentity(IPluginSelf* self,
        SDK::AActor* actor, std::uint32_t persistentId, const Entity& entity,
        bool expectedRewardClass, bool storageActorCompatible,
        SDK::UCrBuildingItemStorageComponent* storageComponent,
        SDK::UCrMassActorComponent* actorMassComponent,
        bool actorMassEntityMatches, SDK::UCrMassActorComponent* storageMassComponent,
        bool storageMassEntityMatches,
        SDK::UFunction* visibilityFunction, SDK::UFunction* materialsFunction,
        SDK::UFunction* occupancyFunction)
    {
        const auto visibilityName = visibilityFunction != nullptr
            ? visibilityFunction->GetName() : "<unresolved>";
        const auto materialsName = materialsFunction != nullptr
            ? materialsFunction->GetName() : "<unresolved>";
        self->logger->Info(self,
            "Replay: reward crate actor persistentId = %u, entity = %d/%d, actor = %p, class = %s, expectedRewardClass = %s, storageBaseCompatible = %s",
            static_cast<unsigned int>(persistentId), entity.Index, entity.SerialNumber, actor,
            actor->Class->GetName().c_str(), expectedRewardClass ? "yes" : "no",
            storageActorCompatible ? "yes" : "no");
        self->logger->Info(self,
            "Replay: reward crate components Storage = %p/%s/%s, actorMassActorComponent = %p/%s, storageMassActorComponent = %p/%s, inventoryType = %u, actorMassEntity = %d/%d, matches = %s, storageMassEntity = %d/%d, matches = %s",
            storageComponent,
            storageComponent != nullptr ? storageComponent->GetName().c_str() : "<null>",
            storageComponent != nullptr && storageComponent->Class != nullptr
                ? storageComponent->Class->GetName().c_str() : "<null>",
            actorMassComponent,
            actorMassComponent != nullptr ? actorMassComponent->GetName().c_str() : "<null>",
            storageMassComponent,
            storageMassComponent != nullptr ? storageMassComponent->GetName().c_str() : "<null>",
            storageComponent != nullptr ? static_cast<unsigned int>(REPLAY_MAPPED_VALUE(
                InventoryType, storageComponent,
                decltype(SDK::UCrBuildingItemStorageComponent::InventoryType))) : 0U,
            actorMassComponent != nullptr ? REPLAY_MAPPED_VALUE(MassEntityHandle,
                actorMassComponent, decltype(SDK::UCrMassActorComponent::EntityHandle)).Index : -1,
            actorMassComponent != nullptr ? REPLAY_MAPPED_VALUE(MassEntityHandle,
                actorMassComponent, decltype(SDK::UCrMassActorComponent::EntityHandle)).SerialNumber : -1,
            actorMassEntityMatches ? "yes" : "no",
            storageMassComponent != nullptr ? REPLAY_MAPPED_VALUE(MassEntityHandle,
                storageMassComponent, decltype(SDK::UCrMassActorComponent::EntityHandle)).Index : -1,
            storageMassComponent != nullptr ? REPLAY_MAPPED_VALUE(MassEntityHandle,
                storageMassComponent, decltype(SDK::UCrMassActorComponent::EntityHandle)).SerialNumber : -1,
            storageMassEntityMatches ? "yes" : "no");
        self->logger->Info(self,
            "Replay: reward crate refresh lookups visibility = %p/%s, materials = %p/%s, nativeIsStorageEmpty = %p",
            visibilityFunction, visibilityName.c_str(), materialsFunction,
            materialsName.c_str(), occupancyFunction);
        if (occupancyFunction == nullptr)
        {
            self->logger->Info(self,
                "Replay: reward crate native occupancy query unavailable reason = storage actor class/function unresolved");
        }
    }
#endif

    /** Dispatches the two existing Blueprint occupancy refreshes once in their authored order. */
    static bool DispatchRewardVisualRefresh(IPluginSelf* self, SDK::AActor* actor,
        SDK::UFunction* visibilityFunction, SDK::UFunction* materialsFunction
#ifdef _DEBUG
        , SDK::UFunction* occupancyFunction, std::uint32_t persistentId,
        const char* inventoryName, const Storage& live, std::uint32_t participantCount,
        std::uint32_t insertedLems, std::uint32_t insertedWarbonds,
        std::int32_t warbondMaxStack
#endif
    )
    {
        bool visibilityParametersReady = NativeApi::ResolveFoundableVisibilityParameters(self);
        PluginMap::ParamsBlock visibilityParameters(0, {});
        std::uint8_t* visibilityInput = nullptr;
        if (visibilityParametersReady)
        {
            const auto& fields = NativeApi::Functions();
            visibilityParameters = PluginMap::ParamsBlockOf(fields.FoundableVisibilitySize,
                { &fields.FoundableVisibilityInput });
            visibilityInput = visibilityParameters.Param("BeginPlay");
            visibilityParametersReady = visibilityParameters
                && fields.FoundableVisibilityInput.resolvedSize == sizeof(bool)
                && visibilityInput != nullptr
                && reinterpret_cast<std::uintptr_t>(visibilityInput) % alignof(bool) == 0;
        }
        if (visibilityParametersReady)
        {
            *reinterpret_cast<bool*>(visibilityInput) = false;
        }
#ifdef _DEBUG
        if (visibilityParametersReady)
        {
            self->logger->Info(self,
                "Replay: reward crate visibility refresh ProcessEvent entering function = %p, BeginPlay = false",
                visibilityFunction);
        }
        else
        {
            self->logger->Warn(self,
                "Replay: reward crate visibility refresh unavailable reason = late parameter mapping unresolved");
        }
#endif
        if (visibilityParametersReady)
        {
            actor->ProcessEvent(visibilityFunction, visibilityParameters.Data());
        }
#ifdef _DEBUG
        if (visibilityParametersReady)
        {
            self->logger->Info(self,
                "Replay: reward crate visibility refresh ProcessEvent returned function = %p",
                visibilityFunction);
        }
        LogNativeOccupancyQuery(self, actor, occupancyFunction, "after visibility");
        self->logger->Info(self,
            "Replay: reward crate material refresh ProcessEvent entering function = %p",
            materialsFunction);
#endif
        actor->ProcessEvent(materialsFunction, nullptr);
#ifdef _DEBUG
        self->logger->Info(self,
            "Replay: reward crate material refresh ProcessEvent returned function = %p",
            materialsFunction);
        LogNativeOccupancyQuery(self, actor, occupancyFunction, "after materials");
        LogReplayRewardContainer(self, "after refresh", persistentId, inventoryName, live,
            participantCount, insertedLems, insertedWarbonds, warbondMaxStack);
#endif
        return visibilityParametersReady;
    }

#ifdef _DEBUG
    /** Logs the exact authoritative inventory contents around the one-shot crate reward merge. */
    static void LogReplayRewardContainer(IPluginSelf* self, const char* stage,
        std::uint32_t persistentId, const char* inventoryName, const Storage& storage,
        std::uint32_t participantCount, std::uint32_t insertedLems,
        std::uint32_t insertedWarbonds, std::int32_t warbondMaxStack)
    {
        if (self == nullptr || self->logger == nullptr)
        {
            return;
        }

        std::uint32_t occupiedStacks = 0;
        std::uint64_t itemUnits = 0;
        const std::uint32_t intendedWarbonds = participantCount * 50;
        const std::int32_t warbondStackSlots = warbondMaxStack > 0
            ? static_cast<std::int32_t>((intendedWarbonds
                + static_cast<std::uint32_t>(warbondMaxStack) - 1)
                / static_cast<std::uint32_t>(warbondMaxStack))
            : -1;
        const std::int32_t minimumRewardSlots = warbondStackSlots >= 0
            ? static_cast<std::int32_t>(participantCount) + warbondStackSlots : -1;
        const auto& items = REPLAY_MAPPED_VALUE(StorageItems, &storage,
            decltype(SDK::FCrItemsStorageContainer::Items));
        for (std::int32_t index = 0; index < items.Num(); ++index)
        {
            const auto& slot = items[index];
            const auto& item = REPLAY_MAPPED_VALUE(StorageItem, &slot,
                decltype(SDK::FCrStorageItem::Item));
            if (REPLAY_MAPPED_VALUE(SimpleItemDataBase, &item,
                    decltype(SDK::FAuSimpleItem::ItemDataBase)) != nullptr
                && Native::HasItemId(REPLAY_MAPPED_VALUE(SimpleItemId, &item,
                    decltype(SDK::FAuSimpleItem::ItemId))))
            {
                ++occupiedStacks;
                const auto count = REPLAY_MAPPED_VALUE(SimpleItemCount, &item,
                    decltype(SDK::FAuSimpleItem::Count));
                if (count > 0)
                {
                    itemUnits += static_cast<std::uint32_t>(count);
                }
            }
        }

        self->logger->Info(self,
            "Replay: reward crate diagnostic stage = %s, persistentId = %u, inventory = %s, arrayRows = %d, occupiedStacks = %u, itemUnits = %llu, intendedLEMs = %u, actualLEMs = %u, intendedWarbonds = %u, actualWarbonds = %u, effectiveWarbondCDOMaxStack = %d, WarbondStackSlotsRequired = %d, minimumRewardSlotsAssumingOneSlotPerLEM = %d",
            stage, static_cast<unsigned int>(persistentId), inventoryName, items.Num(),
            static_cast<unsigned int>(occupiedStacks),
            static_cast<unsigned long long>(itemUnits),
            static_cast<unsigned int>(participantCount), static_cast<unsigned int>(insertedLems),
            static_cast<unsigned int>(intendedWarbonds),
            static_cast<unsigned int>(insertedWarbonds), warbondMaxStack,
            warbondStackSlots, minimumRewardSlots);
    }

    /** Queries the actor's existing reflected native occupancy function without a new binding. */
    static bool QueryNativeStorageEmpty(SDK::AActor* actor, SDK::UFunction* function,
        bool* isEmpty)
    {
        if (actor == nullptr || function == nullptr || isEmpty == nullptr)
        {
            return false;
        }

        const auto& fields = NativeApi::Functions();
        PluginMap::ParamsBlock parameters = PluginMap::ParamsBlockOf(fields.StorageEmptySize,
            { &fields.StorageEmptyOutput });
        if (!parameters || fields.StorageEmptyOutput.resolvedSize != sizeof(bool)
            || fields.FunctionFlagsField.offset < 0
            || fields.FunctionFlagsField.resolvedSize != sizeof(SDK::EFunctionFlags)
            || fields.FunctionFlagsField.offset % alignof(SDK::EFunctionFlags) != 0)
        {
            return false;
        }
        auto* output = parameters.Param("ReturnValue");
        if (output == nullptr || reinterpret_cast<std::uintptr_t>(output) % alignof(bool) != 0)
        {
            return false;
        }
        auto* result = ::new (output) bool{};
        auto* functionFlags = reinterpret_cast<SDK::EFunctionFlags*>(
            reinterpret_cast<std::uint8_t*>(function) + fields.FunctionFlagsField.offset);
        const auto originalFlags = *functionFlags;
        *functionFlags |= static_cast<SDK::EFunctionFlags>(0x400);
        try
        {
            actor->ProcessEvent(function, parameters.Data());
        }
        catch (...)
        {
            *functionFlags = originalFlags;
            return false;
        }
        *functionFlags = originalFlags;
        *isEmpty = *result;
        return true;
    }

    /** Logs IsStorageEmpty immediately around each existing occupancy refresh dispatch. */
    static void LogNativeOccupancyQuery(IPluginSelf* self, SDK::AActor* actor,
        SDK::UFunction* function, const char* stage)
    {
        bool isEmpty = false;
        const bool queried = QueryNativeStorageEmpty(actor, function, &isEmpty);
        self->logger->Info(self,
            "Replay: reward crate native occupancy query stage = %s, dispatched = %s, IsStorageEmpty = %s",
            stage, queried ? "yes" : "no",
            queried ? (isEmpty ? "yes" : "no") : "unavailable");
    }
#endif

    /** Checks whether the saved Mass owner already executed the supplied native spawner GUID. */
    static bool WasExecuted(const ExecutedSet& executed, const std::array<std::uint32_t, 4>& spawnerGuid)
    {
        for (const SDK::FGuid& marker : executed)
        {
            if (Matches(marker, spawnerGuid))
            {
                return true;
            }
        }
        return false;
    }

    /** Maps an owning GUID to its single placement record. */
    static bool FindTargetIndex(const FoundableLootDefinition& definition,
        const SDK::FGuid& spawnerGuid, std::size_t& targetIndex)
    {
        const auto placement = std::ranges::find_if(definition.Placements,
            [&spawnerGuid](const auto& candidate) { return Matches(spawnerGuid, candidate.SpawnerGuid); });
        if (placement == definition.Placements.end())
        {
            return false;
        }
        targetIndex = static_cast<std::size_t>(placement - definition.Placements.begin());
        return true;
    }

    /** Confirms the saved ID still maps in both directions to this built entity. */
    static bool ResolveHandle(SDK::UCrMassPersistentIDSubsystem& ids,
        const SDK::FCrMassPersistentEntityID& key,
        const SDK::FMassEntityHandle& mappedHandle, const void* manager, Entity& handle)
    {
        if (REPLAY_MAPPED_VALUE(PersistentEntityId, &key,
            decltype(SDK::FCrMassPersistentEntityID::ID)) == 0)
        {
            return false;
        }
        handle = mappedHandle;
        auto& handleIdMap = REPLAY_MAPPED_VALUE(PersistentHandleMap, &ids,
            decltype(SDK::UCrMassPersistentIDSubsystem::HandleIDMap));
        auto reverse = handleIdMap.Find(handle, SameHandle);
        return reverse != end(handleIdMap)
            && REPLAY_MAPPED_VALUE(PersistentEntityId, &(*reverse).Value(),
                decltype(SDK::FCrMassPersistentEntityID::ID))
                == REPLAY_MAPPED_VALUE(PersistentEntityId, &key,
                    decltype(SDK::FCrMassPersistentEntityID::ID))
            && NativeApi::Functions().IsMassEntityValid(manager, handle)
            && NativeApi::Functions().FoundableBuilt(manager, handle);
    }

    /** Retains the native replication identities and dirty keys of the copied slot elements. */
    static void CopySlotReplicationState(Storage& destination, const Storage& source)
    {
        const auto& sourceItems = REPLAY_MAPPED_VALUE(StorageItems, &source,
            decltype(SDK::FCrItemsStorageContainer::Items));
        auto& destinationItems = REPLAY_MAPPED_VALUE(StorageItems, &destination,
            decltype(SDK::FCrItemsStorageContainer::Items));
        for (int32_t index = 0; index < sourceItems.Num(); ++index)
        {
            auto& destinationSlot = destinationItems[index];
            const auto& sourceSlot = sourceItems[index];
            static_cast<SDK::FFastArraySerializerItem&>(destinationSlot) = sourceSlot;
            static_cast<SDK::FFastArraySerializerItem&>(REPLAY_MAPPED_VALUE(StorageItem,
                &destinationSlot, decltype(SDK::FCrStorageItem::Item)))
                = REPLAY_MAPPED_VALUE(StorageItem, &sourceSlot,
                    decltype(SDK::FCrStorageItem::Item));
        }
    }

    /** Identifies only the two cooked placements whose second authored row exceeds native capacity. */
    static bool IsKnownCapacityLimitedPlacement(const FoundablePlacement& placement)
    {
        static constexpr std::array<std::uint32_t, 4> clearCapsuleBox{
            0x21ACED5Du, 0x4D6F9C48u, 0xAFE84CBFu, 0x401DD951u};
        static constexpr std::array<std::uint32_t, 4> antidoteBox{
            0xB6BE630Au, 0x4F9B1D92u, 0xD16083B4u, 0x7C966A69u};
        return placement.SpawnerGuid == clearCapsuleBox || placement.SpawnerGuid == antidoteBox;
    }

    /** Validates the existing authored or previously expanded layout without changing any slot. */
    static bool HasPreservedCapacityLayout(const Storage& storage)
    {
        const auto& items = REPLAY_MAPPED_VALUE(StorageItems, &storage,
            decltype(SDK::FCrItemsStorageContainer::Items));
        const auto count = items.Num();
        if (count != 1 && count != 2)
        {
            return false;
        }
        for (int32_t index = 0; index < count; ++index)
        {
            const auto& slot = items[index];
            if (REPLAY_MAPPED_VALUE(StorageColumn, &slot,
                    decltype(SDK::FCrStorageItem::Column)) != index
                || REPLAY_MAPPED_VALUE(StorageRow, &slot,
                    decltype(SDK::FCrStorageItem::Row)) != 0
                || REPLAY_MAPPED_VALUE(StorageOwnerSlot, &slot,
                    decltype(SDK::FCrStorageItem::OwnerSlot)).ID != -1
                || REPLAY_MAPPED_VALUE(StorageDisabled, &slot,
                    decltype(SDK::FCrStorageItem::bIsDisabled))
                || REPLAY_MAPPED_VALUE(StorageItemTypeFilter, &slot,
                    decltype(SDK::FCrStorageItem::ItemTypeFilter)).Num() != 0)
            {
                return false;
            }
        }
        return count == 1 || REPLAY_MAPPED_VALUE(StorageSlotId, &items[0],
            decltype(SDK::FCrStorageItem::SlotID)).ID
            != REPLAY_MAPPED_VALUE(StorageSlotId, &items[1],
                decltype(SDK::FCrStorageItem::SlotID)).ID;
    }

    /** Copies reflected contents while retaining live serializer internals and its transient owner. */
    static void Publish(Storage& live, Storage& staged, const SDK::UScriptStruct* storageType)
    {
        const auto owner = live.Owner;
        NativeApi::Functions().FoundableCopy(storageType, &live, &staged, 1);
        live.Owner = owner;
        CopySlotReplicationState(live, staged);
        live.IDCounter = staged.IDCounter;
        live.ArrayReplicationKey = staged.ArrayReplicationKey;
        NativeApi::Functions().FoundableDirty(&live);
    }
};

/** Initializes independent RNG state and records the beginning of batch work. */
FoundableRegeneration::FoundableRegeneration(IPluginSelf* self, FoundableLootDefinition definition)
    : _self(self), _definition(definition), _items(definition.ItemClassPaths.size()),
      _selectedItems(definition.ItemClassPaths.size()),
      _targets(definition.Placements.size()),
#ifdef _DEBUG
      _selectedLemPaths(definition.ItemClassPaths.size()), _gemFallbackRows(definition.ItemClassPaths.size()),
#endif
      _random(std::random_device{}()), _started(std::chrono::steady_clock::now())
{
}

/** Destroys only the temporary inventories and reports counts for this attempt. */
FoundableRegeneration::~FoundableRegeneration()
{
    for (auto& target : _targets)
    {
        if (target.Staged)
        {
            NativeApi::Functions().FoundableDestroy(_storageType, target.Staged, 1);
            ::operator delete(target.Staged);
        }
    }
    const auto elapsed = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - _started).count();
    _self->logger->Info(_self,
        "Replay: foundables catalog = %zu, targets = %zu, presets = %zu, resolved = %zu, previouslyEmpty = %zu, "
        "previouslyNonempty = %zu, confirmedPartial = %zu, regenerated = %zu, emptyRowExclusions = %zu, "
        "itemClasses = %zu, lemRowsSelected = %zu, presetPlacementsApplied = %zu, generatedStacks = %zu, "
        "authoredCapacityLimitedRows = %zu, failures = %zu, elapsedMs = %.2f",
        _definition.ConsideredCount, _targets.size(), _definition.Presets.size(), _resolved, _empty,
        _withRemainingLoot, _partiallyLooted, _committed,
        _definition.EmptyRowExclusionCount,
        _classesResolved, _lemRowsSelected, _presetPlacementsApplied, _generatedStacks,
        _capacityLimitedRows, _failures, elapsed);
}

/** Records the validation failure and returns false to the reset coordinator. */
bool FoundableRegeneration::Fail(const char* reason)
{
    ++_failures;
    _self->logger->Warn(_self, "Replay: foundable reset denied: %s", reason);
    return false;
}

/** Resolves all data and exercises native removal and insertion before commit. */
bool FoundableRegeneration::Prepare(SDK::UWorld* world, void* entityManager)
{
    if (!world || !entityManager)
    {
        return Fail("authoritative world or Mass entity manager is unavailable");
    }
    if (!NativeApi::BindAssetLookup(*_self->hooks->Engine))
    {
        return Fail("targeted item package and class lookup are unavailable");
    }
    _storageType = NativeApi::Functions().FoundableStorageType();
    if (!_storageType || _storageType->Size != sizeof(SDK::FCrItemsStorageContainer)
        || _storageType->MinAlignment != alignof(SDK::FCrItemsStorageContainer))
    {
        return Fail("native storage layout differs from the compiled SDK");
    }
    if (!ResolveTargets(world, entityManager) || !ResolveItems(world))
    {
        return false;
    }
    for (std::size_t index = 0; index < _definition.Placements.size(); ++index)
    {
        if (!PrepareTarget(_targets[index], _definition.Placements[index]))
        {
            return false;
        }
    }
    _prepared = true;
    return true;
}

/** Rechecks one previously blocked persistent inventory using only native residency evidence. */
FoundableRegeneration::ResidentRepresentationStatus
FoundableRegeneration::CheckResidentRepresentation(SDK::UWorld* world,
    const std::array<std::uint32_t, 4>& spawnerGuid, std::uint32_t persistentId,
    bool usesInputContainer)
{
    void* entityManager = nullptr;
    const SDK::UScriptStruct* actorType = nullptr;
    const Native::Storage* storage = nullptr;
    SDK::FMassEntityHandle handle{};
    if (!Native::ResolveResidentStorage(world, spawnerGuid, persistentId,
        usesInputContainer, &entityManager, &actorType, &storage, &handle))
    {
        return ResidentRepresentationStatus::Unavailable;
    }

    return Native::HasResidentRepresentation(entityManager, handle, actorType, *storage,
        nullptr, nullptr)
        ? ResidentRepresentationStatus::Resident
        : ResidentRepresentationStatus::Retired;
}

/** Adds participant-scaled rewards to the shared FE1 inventory and reports complete delivery. */
bool FoundableRegeneration::AwardReplayCompletionReward(IPluginSelf* self, SDK::UWorld* world,
    const std::array<std::uint32_t, 4>& spawnerGuid, const wchar_t* warbondClassPath,
    std::uint32_t participantCount)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
        || warbondClassPath == nullptr)
    {
        return false;
    }

    if (participantCount == 0)
    {
        LogFailedReplayRewardDelivery(self, 0, "no confirmed FE1 participants");
#ifdef _DEBUG
        self->logger->Info(self,
            "Replay: reward crate visual refresh skipped reason = no confirmed FE1 participants");
#endif
        return false;
    }
    if (!NativeApi::BindAssetLookup(*self->hooks->Engine))
    {
        LogFailedReplayRewardDelivery(self, participantCount, "asset lookup unavailable");
#ifdef _DEBUG
        self->logger->Info(self,
            "Replay: reward crate visual refresh skipped reason = asset lookup unavailable");
#endif
        return false;
    }

#ifdef _DEBUG
    self->logger->Info(self,
        "Replay: reward crate diagnostic placementGuid = %08X-%08X-%08X-%08X, participants = %u",
        static_cast<unsigned int>(spawnerGuid[0]), static_cast<unsigned int>(spawnerGuid[1]),
        static_cast<unsigned int>(spawnerGuid[2]), static_cast<unsigned int>(spawnerGuid[3]),
        static_cast<unsigned int>(participantCount));
#endif

    Native::Storage* live = nullptr;
    void* entityManager = nullptr;
    const SDK::UScriptStruct* actorType = nullptr;
    Native::Entity entity{};
    std::uint32_t persistentId = 0;
    bool usesInputContainer = false;
    std::vector<SDK::UAuItemDataBase*> lemItems;
    SDK::UAuItemDataBase* warbond = nullptr;
    auto* storageType = NativeApi::Functions().FoundableStorageType();
    if (storageType == nullptr || storageType->Size != sizeof(Native::Storage)
        || !Native::ResolveReplayRewardStorage(world, spawnerGuid, &live,
            &entityManager, &actorType, &entity, &persistentId, &usesInputContainer))
    {
        LogFailedReplayRewardDelivery(self, participantCount,
            "reward crate Mass inventory could not be resolved");
#ifdef _DEBUG
        self->logger->Info(self,
            "Replay: reward crate visual refresh skipped reason = storage layout or authoritative Mass inventory resolution failed");
#endif
        return false;
    }

#ifdef _DEBUG
    self->logger->Info(self,
        "Replay: reward crate diagnostic resolved persistentId = %u, inventory = %s, participants = %u",
        static_cast<unsigned int>(persistentId), usesInputContainer ? "Input" : "Main",
        static_cast<unsigned int>(participantCount));
#endif

    ResolveReplayRewardItems(world, warbondClassPath, participantCount, lemItems, &warbond);

    std::uint32_t insertedLems = 0;
    std::uint32_t insertedWarbonds = 0;
    InsertAndRefreshReplayReward(self, *live, entityManager, actorType, entity,
        persistentId, usesInputContainer, lemItems, warbond, participantCount,
        &insertedLems, &insertedWarbonds);
    return LogReplayRewardDelivery(self, participantCount, insertedLems, insertedWarbonds);
}

/** Selects one Tier 3 candidate per participant, allowing repeated definitions across selections. */
bool FoundableRegeneration::ResolveReplayRewardLems(
    SDK::UWorld* world, std::uint32_t participantCount,
    std::vector<SDK::UAuItemDataBase*>& items)
{
    auto* database = NativeApi::Functions().FoundableGetItems(world);
    auto* classClass = static_cast<SDK::UClass*>(NativeApi::AssetLookup().FindObjectByName(
        nullptr, nullptr, L"/Script/CoreUObject.Class", false));
    if (database == nullptr || classClass == nullptr)
    {
        return false;
    }

    auto* itemBase = static_cast<SDK::UClass*>(NativeApi::AssetLookup().FindObjectByName(
        classClass, nullptr, L"/Script/AuItems.AuItemDataBase", false));
    auto* gemBase = static_cast<SDK::UClass*>(NativeApi::AssetLookup().FindObjectByName(
        classClass, nullptr, L"/Script/Chimera.CrGemItemData", false));
    if (itemBase == nullptr || gemBase == nullptr)
    {
        return false;
    }

    items.clear();
    items.reserve(participantCount);
    std::mt19937 random(std::random_device{}());
    constexpr std::array<AuthoredLemRow, 1> row{{{0, ReplayLemTier::Tier3}}};
    for (std::uint32_t participant = 0; participant < participantCount; ++participant)
    {
        SDK::UAuItemDataBase* selectedItem = nullptr;
        LemSelection::SelectTier(ReplayLemTier::Tier3, row, random,
            [&](const AuthoredLemRow&, const ReplayLemDefinition& definition)
            {
                auto* itemClass = Native::LoadItemClass(definition.ItemClassPath, classClass);
                selectedItem = LemSelection::GetGemDefault(
                    itemClass, itemBase, gemBase, definition.Category);
                if (selectedItem == nullptr)
                {
                    return false;
                }
                NativeApi::Functions().FoundableRegister(database, selectedItem);
                return true;
            },
            [](const AuthoredLemRow&, bool)
            {
            });
        if (selectedItem != nullptr)
        {
            items.push_back(selectedItem);
        }
    }
    return items.size() == participantCount;
}

/** Resolves the Warbond CDO independently so unavailable LEM candidates do not block Warbonds. */
void FoundableRegeneration::ResolveReplayRewardItems(SDK::UWorld* world,
    const wchar_t* warbondClassPath, std::uint32_t participantCount,
    std::vector<SDK::UAuItemDataBase*>& lemItems, SDK::UAuItemDataBase** warbond)
{
    if (warbond == nullptr)
    {
        return;
    }

    *warbond = nullptr;
    ResolveReplayRewardLems(world, participantCount, lemItems);
    auto* classClass = static_cast<SDK::UClass*>(NativeApi::AssetLookup().FindObjectByName(
        nullptr, nullptr, L"/Script/CoreUObject.Class", false));
    auto* itemBase = classClass != nullptr ? static_cast<SDK::UClass*>(
        NativeApi::AssetLookup().FindObjectByName(classClass, nullptr,
            L"/Script/AuItems.AuItemDataBase", false)) : nullptr;
    auto* warbondClass = classClass != nullptr
        ? Native::LoadItemClass(warbondClassPath, classClass) : nullptr;
    if (itemBase != nullptr)
    {
        *warbond = Native::GetItemDefault(warbondClass, itemBase);
    }
    if (*warbond != nullptr && REPLAY_MAPPED_VALUE(ItemStackingType, *warbond, decltype(SDK::UAuItemDataBase::StackingType)) != SDK::ENxItemStackType::StackByType)
    {
        *warbond = nullptr;
    }
    if (*warbond != nullptr)
    {
        auto* database = NativeApi::Functions().FoundableGetItems(world);
        if (database != nullptr)
        {
            NativeApi::Functions().FoundableRegister(database, *warbond);
        }
        else
        {
            *warbond = nullptr;
        }
    }
}

/** Inserts each reward independently so native capacity shortages retain all successful items. */
void FoundableRegeneration::InsertReplayReward(SDK::FCrItemsStorageContainer& live,
    const std::vector<SDK::UAuItemDataBase*>& lemItems, SDK::UAuItemDataBase* warbond,
    std::uint32_t warbondQuantity, std::uint32_t* insertedLems,
    std::uint32_t* insertedWarbonds)
{
    if (insertedLems == nullptr || insertedWarbonds == nullptr)
    {
        return;
    }

    *insertedLems = 0;
    *insertedWarbonds = 0;
    for (SDK::UAuItemDataBase* item : lemItems)
    {
        if (item != nullptr && REPLAY_MAPPED_VALUE(ItemMaxStack, item, decltype(SDK::UAuItemDataBase::MaxStack)) > 0
            && InsertReplayRewardStack(live, item, 1) == 0)
        {
            ++*insertedLems;
        }
    }

    if (warbond == nullptr || REPLAY_MAPPED_VALUE(ItemMaxStack, warbond, decltype(SDK::UAuItemDataBase::MaxStack)) <= 0)
    {
        return;
    }

    while (warbondQuantity > 0)
    {
        const std::uint32_t stackQuantity = (std::min)(warbondQuantity,
            static_cast<std::uint32_t>(REPLAY_MAPPED_VALUE(ItemMaxStack, warbond, decltype(SDK::UAuItemDataBase::MaxStack))));
        const std::uint32_t uninserted = InsertReplayRewardStack(live, warbond, stackQuantity);
        *insertedWarbonds += stackQuantity - uninserted;
        warbondQuantity -= stackQuantity;
    }
}

/** Commits all reward stacks, then refreshes the same Mass entity's current actor once. */
void FoundableRegeneration::InsertAndRefreshReplayReward(
    IPluginSelf* self, SDK::FCrItemsStorageContainer& live, void* entityManager,
    const SDK::UScriptStruct* actorType, const SDK::FMassEntityHandle& entity,
    std::uint32_t persistentId, bool usesInputContainer,
    const std::vector<SDK::UAuItemDataBase*>& lemItems, SDK::UAuItemDataBase* warbond,
    std::uint32_t participantCount, std::uint32_t* insertedLems,
    std::uint32_t* insertedWarbonds)
{
#ifdef _DEBUG
    const std::int32_t warbondMaxStack = warbond != nullptr ? REPLAY_MAPPED_VALUE(ItemMaxStack, warbond, decltype(SDK::UAuItemDataBase::MaxStack)) : 0;
    const char* inventoryName = usesInputContainer ? "Input" : "Main";
    Native::LogReplayRewardContainer(self, "before insertion", persistentId,
        inventoryName, live,
        participantCount, 0, 0, warbondMaxStack);
#endif
    InsertReplayReward(live, lemItems, warbond, participantCount * 50,
        insertedLems, insertedWarbonds);
#ifdef _DEBUG
    Native::LogReplayRewardContainer(self, "after insertion", persistentId,
        inventoryName, live,
        participantCount, *insertedLems, *insertedWarbonds, warbondMaxStack);
#endif
    if (*insertedLems == 0 && *insertedWarbonds == 0)
    {
#ifdef _DEBUG
        self->logger->Info(self,
            "Replay: reward crate visual refresh skipped reason = no positive item insertion, persistentId = %u",
            static_cast<unsigned int>(persistentId));
#endif
        return;
    }

    const char* ownerResolutionStatus = nullptr;
    const char* fragmentResolutionStatus = nullptr;
    SDK::AActor* actorRepresentation = Native::ResolveResidentActor(
        entityManager, entity, actorType, live, usesInputContainer,
        &ownerResolutionStatus, &fragmentResolutionStatus);
#ifdef _DEBUG
    self->logger->Info(self,
        "Replay: reward crate resident actor resolution persistentId = %u, storageOwner = %s, massActorFragment = %s, actor = %p",
        static_cast<unsigned int>(persistentId), ownerResolutionStatus,
        fragmentResolutionStatus, actorRepresentation);
#endif
    if (actorRepresentation == nullptr)
    {
#ifdef _DEBUG
        self->logger->Info(self,
            "Replay: reward crate visual refresh skipped storageOwner = %s, massActorFragment = %s, persistentId = %u",
            ownerResolutionStatus, fragmentResolutionStatus,
            static_cast<unsigned int>(persistentId));
#endif
        return;
    }

    if (!Native::RefreshRewardVisualState(self, actorRepresentation, persistentId,
        usesInputContainer ? "Input" : "Main", live, participantCount,
        *insertedLems, *insertedWarbonds,
        warbond != nullptr ? REPLAY_MAPPED_VALUE(ItemMaxStack, warbond, decltype(SDK::UAuItemDataBase::MaxStack)) : 0, entity))
    {
        self->logger->Warn(self,
            "Replay: reward crate occupancy visual refresh was unavailable, inventory delivery is unchanged");
    }
}

/** Uses the native merge return value to count a single intended stack accurately. */
std::uint32_t FoundableRegeneration::InsertReplayRewardStack(
    SDK::FCrItemsStorageContainer& live, SDK::UAuItemDataBase* item,
    std::uint32_t quantity)
{
    SDK::FAuSimpleItem stack{};
    stack.ReplicationID = -1;
    stack.ReplicationKey = -1;
    stack.MostRecentArrayReplicationKey = -1;
    REPLAY_MAPPED_VALUE(SimpleItemId, &stack, decltype(SDK::FAuSimpleItem::ItemId))
        = NativeApi::Functions().FoundableGenerate();
    REPLAY_MAPPED_VALUE(SimpleItemDataBase, &stack,
        decltype(SDK::FAuSimpleItem::ItemDataBase)) = item;
    REPLAY_MAPPED_VALUE(SimpleItemCount, &stack, decltype(SDK::FAuSimpleItem::Count))
        = static_cast<std::int32_t>(quantity);
    if (item == nullptr || REPLAY_MAPPED_VALUE(ItemMaxStack, item, decltype(SDK::UAuItemDataBase::MaxStack)) < static_cast<std::int32_t>(quantity)
        || !Native::HasItemId(REPLAY_MAPPED_VALUE(SimpleItemId, &stack,
            decltype(SDK::FAuSimpleItem::ItemId))))
    {
        return quantity;
    }

    return static_cast<std::uint32_t>(NativeApi::Functions().FoundableMerge(&live, stack, false));
}

/** Logs complete, partial, or failed delivery without affecting accepted FE1 completion. */
bool FoundableRegeneration::LogReplayRewardDelivery(IPluginSelf* self,
    std::uint32_t participantCount, std::uint32_t insertedLems,
    std::uint32_t insertedWarbonds)
{
    const std::uint32_t intendedWarbonds = participantCount * 50;
    const bool complete = insertedLems == participantCount
        && insertedWarbonds == intendedWarbonds;
    const char* outcome = complete ? "complete"
        : (insertedLems > 0 || insertedWarbonds > 0 ? "partial" : "failed");
    self->logger->Info(self,
        "Replay: FE1 participant reward delivery = %s, participants = %u, intendedLEMs = %u, insertedLEMs = %u, intendedWarbonds = %u, insertedWarbonds = %u",
        outcome, static_cast<unsigned int>(participantCount),
        static_cast<unsigned int>(participantCount), static_cast<unsigned int>(insertedLems),
        static_cast<unsigned int>(intendedWarbonds), static_cast<unsigned int>(insertedWarbonds));
    return complete;
}

/** Logs a failed preflight without mutating the existing reward inventory. */
void FoundableRegeneration::LogFailedReplayRewardDelivery(IPluginSelf* self,
    std::uint32_t participantCount, const char* reason)
{
    self->logger->Warn(self,
        "Replay: FE1 participant reward delivery = failed, participants = %u, intendedLEMs = %u, intendedWarbonds = %u, insertedLEMs = 0, insertedWarbonds = 0, reason = %s",
        static_cast<unsigned int>(participantCount), static_cast<unsigned int>(participantCount),
        static_cast<unsigned int>(participantCount * 50), reason);
}

/** Copies the exact identity captured at the resident-storage preflight rejection. */
bool FoundableRegeneration::GetResidentDeferral(
    std::array<std::uint32_t, 4>* spawnerGuid, std::uint32_t* persistentId,
    bool* usesInputContainer) const
{
    if (!_residentDeferral || spawnerGuid == nullptr || persistentId == nullptr
        || usesInputContainer == nullptr)
    {
        return false;
    }

    *spawnerGuid = _residentDeferralSpawnerGuid;
    *persistentId = _residentDeferralPersistentId;
    *usesInputContainer = _residentDeferralUsesInputContainer;
    return true;
}

/** Loads the targeted cooked definitions before borrowing any Mass fragment pointers. */
bool FoundableRegeneration::ResolveItems(SDK::UWorld* world)
{
    auto* itemDatabase = NativeApi::Functions().FoundableGetItems(world);
    auto* classClass = static_cast<SDK::UClass*>(NativeApi::AssetLookup().FindObjectByName(
        nullptr, nullptr, L"/Script/CoreUObject.Class", false));
    auto* itemBase = static_cast<SDK::UClass*>(NativeApi::AssetLookup().FindObjectByName(
        classClass, nullptr, L"/Script/AuItems.AuItemDataBase", false));
    if (!itemDatabase || !classClass || !itemBase)
    {
        return Fail("authoritative item database or native item base is unavailable");
    }
    for (std::size_t index = 0; index < _items.size(); ++index)
    {
        auto* itemClass = Native::LoadItemClass(_definition.ItemClassPaths[index], classClass);
        _items[index] = Native::GetItemDefault(itemClass, itemBase);
        if (!_items[index] || REPLAY_MAPPED_VALUE(ItemUiType, _items[index], decltype(SDK::UAuItemDataBase::UIItemType)) == SDK::EUIItemType::BlueprintItem
            || REPLAY_MAPPED_VALUE(ItemMaxStack, _items[index], decltype(SDK::UAuItemDataBase::MaxStack)) <= 0)
        {
            return Fail("authored item CDO or effective native MaxStack failed validation");
        }
        NativeApi::Functions().FoundableRegister(itemDatabase, _items[index]);
        ++_classesResolved;
    }
    _selectedItems = _items;
#ifdef _DEBUG
    std::copy(_definition.ItemClassPaths.begin(), _definition.ItemClassPaths.end(), _selectedLemPaths.begin());
    std::fill(_gemFallbackRows.begin(), _gemFallbackRows.end(), false);
#endif
    auto* gemBase = static_cast<SDK::UClass*>(NativeApi::AssetLookup().FindObjectByName(
        classClass, nullptr, L"/Script/Chimera.CrGemItemData", false));
    return PrepareGemReplacements(classClass, itemBase, gemBase, itemDatabase);
}

/** Resolves tier-matched Gem rows while retaining authored items if no candidate validates. */
bool FoundableRegeneration::PrepareGemReplacements(SDK::UClass* classClass, SDK::UClass* itemBase,
    SDK::UClass* gemBase, SDK::UAuItemDataBaseSubsystem* itemDatabase)
{
    if (!gemBase)
    {
#ifdef _DEBUG
        for (const auto& authoredRow : _definition.AuthoredLemRows)
        {
            _gemFallbackRows[authoredRow.ItemClassIndex] = true;
        }
        LogGemSelectionDiagnostics();
#endif
        return true;
    }
    PrepareGemTier(ReplayLemTier::Tier1, classClass, itemBase, gemBase, itemDatabase);
    PrepareGemTier(ReplayLemTier::Tier2, classClass, itemBase, gemBase, itemDatabase);
    PrepareGemTier(ReplayLemTier::Tier3, classClass, itemBase, gemBase, itemDatabase);
#ifdef _DEBUG
    LogGemSelectionDiagnostics();
#endif
    return true;
}

/** Randomizes one tier's candidate order and assigns distinct validated definitions to its authored rows. */
void FoundableRegeneration::PrepareGemTier(ReplayLemTier tier, SDK::UClass* classClass,
    SDK::UClass* itemBase, SDK::UClass* gemBase, SDK::UAuItemDataBaseSubsystem* itemDatabase)
{
    LemSelection::SelectTier(tier, _definition.AuthoredLemRows, _random,
        [&](const Replay::AuthoredLemRow& row, const ReplayLemDefinition& definition)
        {
            auto* itemClass = Native::LoadItemClass(definition.ItemClassPath, classClass);
            auto* item = LemSelection::GetGemDefault(itemClass, itemBase, gemBase, definition.Category);
            if (!item)
            {
                return false;
            }

            _selectedItems[row.ItemClassIndex] = item;
            NativeApi::Functions().FoundableRegister(itemDatabase, item);
            ++_lemRowsSelected;
#ifdef _DEBUG
            _selectedLemPaths[row.ItemClassIndex] = definition.ItemClassPath;
#endif
            return true;
        },
        [&](const Replay::AuthoredLemRow& row, bool selected)
        {
#ifdef _DEBUG
            _gemFallbackRows[row.ItemClassIndex] = !selected;
#else
            (void)row;
            (void)selected;
#endif
        });
}

#ifdef _DEBUG
/** Emits one bounded record per authored Gem row, including authored fallback status. */
void FoundableRegeneration::LogGemSelectionDiagnostics() const
{
    for (const auto& authoredRow : _definition.AuthoredLemRows)
    {
        _self->logger->Debug(_self,
            "Replay: %s LEM selection original = %ls, selected = %ls, tier = %u, fallbackAuthored = %s",
            _definition.FacilityName,
            _definition.ItemClassPaths[authoredRow.ItemClassIndex],
            _selectedLemPaths[authoredRow.ItemClassIndex], static_cast<unsigned int>(authoredRow.Tier),
            _gemFallbackRows[authoredRow.ItemClassIndex] ? "yes" : "no");
    }
}
#endif

/** Reads the live ownership map and borrows only fully validated nonresident inventories. */
bool FoundableRegeneration::ResolveTargets(SDK::UWorld* world, void* entityManager)
{
    auto* save = NativeApi::Functions().GetMassSaveSubsystem(world);
    auto* ids = NativeApi::Functions().FoundableGetIds(world);
    auto* foundableType = NativeApi::Functions().FoundableFragmentType();
    auto* inventoryType = NativeApi::Functions().FoundableInventoryType();
    auto* actorType = static_cast<SDK::UScriptStruct*>(NativeApi::AssetLookup().FindObjectByName(
        nullptr, nullptr, L"/Script/MassActors.MassActorFragment", false));
    if (!save || !ids || !foundableType || !inventoryType || !actorType)
    {
        return Fail("authoritative Mass subsystem or fragment types are unavailable");
    }
    const auto* saveBytes = reinterpret_cast<const std::byte*>(save);
    const auto& owners = *reinterpret_cast<const Native::OwnershipMap*>(saveBytes + NativeApi::Functions().FoundableOwnership.Offset);
    const auto& executed = *reinterpret_cast<const Native::ExecutedSet*>(
        saveBytes + NativeApi::Functions().ExecutedSpawnerGuids.Offset);
    for (const auto& entry : owners)
    {
        if (!ResolveTargetEntry(entry.Key(),
            REPLAY_MAPPED_VALUE(FoundableSpawnDataSpawnerGuid, &entry.Value(),
                decltype(SDK::FCrFoundableEntitySpawnData::OwningSpawnerGuid)),
            entityManager, *ids, foundableType, inventoryType, actorType, &executed))
        {
            return false;
        }
    }
    return _resolved == _targets.size() || Fail("one or more supported GUIDs have no live persistent inventory");
}

/** Resolves one GUID-matched entity and borrows only its validated nonresident inventory. */
bool FoundableRegeneration::ResolveTargetEntry(const SDK::FCrMassPersistentEntityID& persistentId,
    const SDK::FGuid& spawnerGuid, void* entityManager, SDK::UCrMassPersistentIDSubsystem& ids,
    SDK::UScriptStruct* foundableType, SDK::UScriptStruct* inventoryType,
    SDK::UScriptStruct* actorType, const void* executedSet)
{
    std::size_t targetIndex = 0;
    if (!Native::FindTargetIndex(_definition, spawnerGuid, targetIndex))
    {
        return true;
    }
    const auto& placement = _definition.Placements[targetIndex];
    const auto& expectedGuid = placement.SpawnerGuid;
    auto& target = _targets[targetIndex];
    SDK::FMassEntityHandle handle{};
    auto persistentEntry = REPLAY_MAPPED_VALUE(PersistentIdMap, &ids, decltype(SDK::UCrMassPersistentIDSubsystem::IDHandleMap)).Find(persistentId, Native::SamePersistentId);
    if (target.Live || persistentEntry == end(REPLAY_MAPPED_VALUE(PersistentIdMap, &ids, decltype(SDK::UCrMassPersistentIDSubsystem::IDHandleMap)))
        || !Native::ResolveHandle(ids, (*persistentEntry).Key(),
            (*persistentEntry).Value(), entityManager, handle))
    {
        return Fail("duplicate or invalid persistent identity for a supported GUID");
    }
    const auto* foundable = static_cast<const SDK::FCrMassFoundableFragment*>(
        NativeApi::Functions().FoundableFragment(entityManager, handle, foundableType));
    auto* inventory = static_cast<SDK::FCrInventoryFragment*>(
        NativeApi::Functions().FoundableFragment(entityManager, handle, inventoryType));
    const auto& executed = *static_cast<const Native::ExecutedSet*>(executedSet);
    if (!foundable || !inventory || !Native::Matches(REPLAY_MAPPED_VALUE(FoundableSpawnerGuid, foundable, decltype(SDK::FCrMassFoundableFragment::OwningSpawnerGuid)), expectedGuid)
        || !Native::WasExecuted(executed, expectedGuid))
    {
        return Fail("foundable template ownership, executed marker or inventory validation failed");
    }
    target.UsesInputContainer = placement.Inventory == FoundableInventorySelection::PreferPopulatedInput
        && REPLAY_MAPPED_VALUE(StorageItems,
            &REPLAY_MAPPED_VALUE(InventoryInput, inventory,
                decltype(SDK::FCrInventoryFragment::InputInventoryContainer)),
            decltype(SDK::FCrItemsStorageContainer::Items)).Num() > 0;
    auto& storage = target.UsesInputContainer
        ? REPLAY_MAPPED_VALUE(InventoryInput, inventory,
            decltype(SDK::FCrInventoryFragment::InputInventoryContainer))
        : REPLAY_MAPPED_VALUE(InventoryMain, inventory,
            decltype(SDK::FCrInventoryFragment::MainInventoryContainer));
    bool storageOwnerValid = false;
    bool actorRepresentationValid = false;
    if (Native::HasResidentRepresentation(entityManager, handle, actorType, storage,
        &storageOwnerValid, &actorRepresentationValid))
    {
        _residentDeferral = true;
        _residentDeferralPersistentId = REPLAY_MAPPED_VALUE(PersistentEntityId, &persistentId, decltype(SDK::FCrMassPersistentEntityID::ID));
        _residentDeferralSpawnerGuid = expectedGuid;
        _residentDeferralUsesInputContainer = target.UsesInputContainer;
        _self->logger->Warn(_self,
            "Replay: foundable resident representation details persistentId = %u, storageOwnerValid = %s, massActorValid = %s",
            REPLAY_MAPPED_VALUE(PersistentEntityId, &persistentId, decltype(SDK::FCrMassPersistentEntityID::ID)), storageOwnerValid ? "yes" : "no",
            actorRepresentationValid ? "yes" : "no");
        return Fail("foundable still has a resident storage representation");
    }
    target.Live = &storage;
    target.PersistentId = REPLAY_MAPPED_VALUE(PersistentEntityId, &persistentId, decltype(SDK::FCrMassPersistentEntityID::ID));
    target.SpawnerGuid = expectedGuid;
    ++_resolved;
    return true;
}

/** Copies the native slot data into independent storage and performs the planned replacement. */
bool FoundableRegeneration::PrepareTarget(Target& target, const FoundablePlacement& placement)
{
    const auto previouslyNonempty = _withRemainingLoot;
    if (!StageTargetInventory(target))
    {
        return false;
    }
    if (Native::IsKnownCapacityLimitedPlacement(placement)
        && (target.UsesInputContainer || !Native::HasPreservedCapacityLayout(*target.Staged)))
    {
        return Fail("known capacity-limited lootbox has an unexpected existing slot layout");
    }
    if (_withRemainingLoot != previouslyNonempty && HasAuthoredLootShortfall(*target.Live, placement))
    {
        ++_partiallyLooted;
    }
    const auto authoredRows = _definition.GetLootRows(placement);
    for (std::size_t rowIndex = 0; rowIndex < authoredRows.size(); ++rowIndex)
    {
        if (!InsertLootRow(target, placement, authoredRows[rowIndex], true, rowIndex))
        {
            return false;
        }
    }
    const auto presetRows = _definition.GetPresetRows(placement);
    for (std::size_t rowIndex = 0; rowIndex < presetRows.size(); ++rowIndex)
    {
        if (!InsertLootRow(target, placement, presetRows[rowIndex], false, rowIndex))
        {
            return false;
        }
    }
    _presetPlacementsApplied += !presetRows.empty();
    for (const auto& slot : REPLAY_MAPPED_VALUE(StorageItems, target.Staged, decltype(SDK::FCrItemsStorageContainer::Items)))
    {
        const auto& item = REPLAY_MAPPED_VALUE(StorageItem, &slot,
            decltype(SDK::FCrStorageItem::Item));
        _generatedStacks += REPLAY_MAPPED_VALUE(SimpleItemCount, &item,
            decltype(SDK::FAuSimpleItem::Count)) > 0;
    }
    return true;
}

/** Deep-copies the native inventory and clears only its independent staging copy. */
bool FoundableRegeneration::StageTargetInventory(Target& target)
{
    target.Staged = static_cast<SDK::FCrItemsStorageContainer*>(
        ::operator new(sizeof(SDK::FCrItemsStorageContainer), std::nothrow));
    if (!target.Staged)
    {
        return Fail("could not allocate staging storage");
    }
    NativeApi::Functions().FoundableInitialize(_storageType, target.Staged, 1);
    NativeApi::Functions().FoundableCopy(_storageType, target.Staged, target.Live, 1);
    Native::CopySlotReplicationState(*target.Staged, *target.Live);
    target.Staged->Owner.ObjectIndex = -1;
    target.Staged->Owner.ObjectSerialNumber = 0;
    target.Staged->IDCounter = target.Live->IDCounter;
    target.Staged->ArrayReplicationKey = target.Live->ArrayReplicationKey;
    return RemoveStoredItems(*target.Staged) || Fail("native removal did not clear the staged inventory");
}

/** Gives each bounded native stack a fresh item identity and uses native slot/filter handling. */
bool FoundableRegeneration::InsertNativeStack(Target& target, SDK::UAuItemDataBase* item,
    int quantity, std::int32_t& uninserted)
{
    if (!item || REPLAY_MAPPED_VALUE(ItemMaxStack, item, decltype(SDK::UAuItemDataBase::MaxStack)) <= 0 || quantity <= 0 || quantity > REPLAY_MAPPED_VALUE(ItemMaxStack, item, decltype(SDK::UAuItemDataBase::MaxStack)))
    {
        return false;
    }
    SDK::FAuSimpleItem stack{};
    stack.ReplicationID = -1;
    stack.ReplicationKey = -1;
    stack.MostRecentArrayReplicationKey = -1;
    REPLAY_MAPPED_VALUE(SimpleItemId, &stack, decltype(SDK::FAuSimpleItem::ItemId))
        = NativeApi::Functions().FoundableGenerate();
    REPLAY_MAPPED_VALUE(SimpleItemDataBase, &stack,
        decltype(SDK::FAuSimpleItem::ItemDataBase)) = item;
    REPLAY_MAPPED_VALUE(SimpleItemCount, &stack, decltype(SDK::FAuSimpleItem::Count)) = quantity;
    if (!Native::HasItemId(REPLAY_MAPPED_VALUE(SimpleItemId, &stack,
        decltype(SDK::FAuSimpleItem::ItemId))))
    {
        return false;
    }
    uninserted = NativeApi::Functions().FoundableMerge(target.Staged, stack, false);
    return true;
}

/** Detects a guaranteed authored or preset-row shortfall without assuming variable roll values. */
bool FoundableRegeneration::HasAuthoredLootShortfall(const SDK::FCrItemsStorageContainer& storage,
    const FoundablePlacement& placement) const
{
    std::vector<std::int64_t> required(_definition.ItemClassPaths.size());
    const auto authoredRows = _definition.GetLootRows(placement);
    const bool nativeOneSlotCapacity = Native::IsKnownCapacityLimitedPlacement(placement)
        && REPLAY_MAPPED_VALUE(StorageItems, &storage, decltype(SDK::FCrItemsStorageContainer::Items)).Num() == 1 && Native::HasPreservedCapacityLayout(storage);
    const auto expectedAuthoredRows = nativeOneSlotCapacity
        ? std::min<std::size_t>(authoredRows.size(), 1) : authoredRows.size();
    for (std::size_t rowIndex = 0; rowIndex < expectedAuthoredRows; ++rowIndex)
    {
        const auto& row = authoredRows[rowIndex];
        if (row.ProbabilityOfSpawn >= 100.0f)
        {
            required[row.ItemClassIndex] += row.MinimumQuantity;
        }
    }
    for (const auto& row : _definition.GetPresetRows(placement))
    {
        if (row.ProbabilityOfSpawn >= 100.0f)
        {
            required[row.ItemClassIndex] += row.MinimumQuantity;
        }
    }
    for (const auto& slot : REPLAY_MAPPED_VALUE(StorageItems, &storage, decltype(SDK::FCrItemsStorageContainer::Items)))
    {
        const auto& storedItem = REPLAY_MAPPED_VALUE(StorageItem, &slot,
            decltype(SDK::FCrStorageItem::Item));
        const auto itemDataBase = REPLAY_MAPPED_VALUE(SimpleItemDataBase, &storedItem,
            decltype(SDK::FAuSimpleItem::ItemDataBase));
        const auto item = std::ranges::find(_items, itemDataBase);
        if (item != _items.end())
        {
            required[item - _items.begin()] -= REPLAY_MAPPED_VALUE(SimpleItemCount,
                &storedItem, decltype(SDK::FAuSimpleItem::Count));
        }
    }
    return std::ranges::any_of(required, [](std::int64_t count) { return count > 0; });
}

/** Uses full-stack native removal, preserving each existing slot and its restrictions. */
bool FoundableRegeneration::RemoveStoredItems(SDK::FCrItemsStorageContainer& storage)
{
    bool hadLoot = false;
    for (auto& slot : REPLAY_MAPPED_VALUE(StorageItems, &storage, decltype(SDK::FCrItemsStorageContainer::Items)))
    {
        auto& item = REPLAY_MAPPED_VALUE(StorageItem, &slot,
            decltype(SDK::FCrStorageItem::Item));
        const auto itemCount = REPLAY_MAPPED_VALUE(SimpleItemCount, &item,
            decltype(SDK::FAuSimpleItem::Count));
        const auto itemDataBase = REPLAY_MAPPED_VALUE(SimpleItemDataBase, &item,
            decltype(SDK::FAuSimpleItem::ItemDataBase));
        const auto& itemId = REPLAY_MAPPED_VALUE(SimpleItemId, &item,
            decltype(SDK::FAuSimpleItem::ItemId));
        if (itemCount == 0 && !itemDataBase && !Native::HasItemId(itemId))
        {
            continue;
        }
        if (itemCount <= 0 || !itemDataBase || !Native::HasItemId(itemId))
        {
            return false;
        }
        hadLoot = true;
        NativeApi::Functions().FoundableRemove(&storage, itemId, itemCount);
        if (REPLAY_MAPPED_VALUE(SimpleItemCount, &item,
                decltype(SDK::FAuSimpleItem::Count))
            || REPLAY_MAPPED_VALUE(SimpleItemDataBase, &item,
                decltype(SDK::FAuSimpleItem::ItemDataBase))
            || Native::HasItemId(REPLAY_MAPPED_VALUE(SimpleItemId, &item,
                decltype(SDK::FAuSimpleItem::ItemId))))
        {
            return false;
        }
    }
    _withRemainingLoot += hadLoot;
    _empty += !hadLoot;
    return true;
}

/** Rolls one final stack, retaining only the two verified vanilla capacity overflows. */
bool FoundableRegeneration::InsertLootRow(Target& target, const FoundablePlacement& placement,
    const FoundableLootRow& row, bool authoredRow, std::size_t rowIndex)
{
    if (row.ProbabilityOfSpawn < 100.0f
        && std::uniform_real_distribution<float>(0.0f, 100.0f)(_random) >= row.ProbabilityOfSpawn)
    {
        return true;
    }
    auto* item = _selectedItems[row.ItemClassIndex];
    const int quantity = std::uniform_int_distribution<int>(row.MinimumQuantity, row.MaximumQuantity)(_random);
    if (!item || REPLAY_MAPPED_VALUE(ItemMaxStack, item, decltype(SDK::UAuItemDataBase::MaxStack)) <= 0 || quantity <= 0)
    {
        return Fail("loot row item or effective native MaxStack is invalid");
    }
    int remaining = quantity;
    while (remaining > 0)
    {
        const int stackQuantity = remaining < REPLAY_MAPPED_VALUE(ItemMaxStack, item, decltype(SDK::UAuItemDataBase::MaxStack)) ? remaining : REPLAY_MAPPED_VALUE(ItemMaxStack, item, decltype(SDK::UAuItemDataBase::MaxStack));
        std::int32_t uninserted = 0;
        if (!InsertNativeStack(target, item, stackQuantity, uninserted))
        {
            return Fail("the native item ID generator returned an empty identity");
        }
        if (uninserted != 0)
        {
            const auto authoredRows = _definition.GetLootRows(placement);
            static constexpr std::array<std::uint32_t, 4> clearCapsuleBox{
                0x21ACED5Du, 0x4D6F9C48u, 0xAFE84CBFu, 0x401DD951u};
            static constexpr std::array<std::uint32_t, 4> antidoteBox{
                0xB6BE630Au, 0x4F9B1D92u, 0xD16083B4u, 0x7C966A69u};
            const bool isClearCapsuleOverflow = placement.SpawnerGuid == clearCapsuleBox
                && authoredRows.size() == 2 && authoredRows[0].ItemClassIndex == 14
                && authoredRows[1].ItemClassIndex == 21
                && row.MinimumQuantity == 1 && row.MaximumQuantity == 1;
            const bool isAntidoteOverflow = placement.SpawnerGuid == antidoteBox
                && authoredRows.size() == 2 && authoredRows[0].ItemClassIndex == 4
                && authoredRows[1].ItemClassIndex == 21
                && row.MinimumQuantity == 2 && row.MaximumQuantity == 2;
            const auto& stagedItems = REPLAY_MAPPED_VALUE(StorageItems, target.Staged,
                decltype(SDK::FCrItemsStorageContainer::Items));
            const auto* preservedItem = stagedItems.Num() > 0
                ? &REPLAY_MAPPED_VALUE(StorageItem, &stagedItems[0],
                    decltype(SDK::FCrStorageItem::Item)) : nullptr;
            const bool knownCapacityOverflow = authoredRow && rowIndex == 1
                && Native::IsKnownCapacityLimitedPlacement(placement)
                && !target.UsesInputContainer && REPLAY_MAPPED_VALUE(StorageItems, target.Live, decltype(SDK::FCrItemsStorageContainer::Items)).Num() == 1
                && REPLAY_MAPPED_VALUE(StorageItems, target.Staged, decltype(SDK::FCrItemsStorageContainer::Items)).Num() == 1
                && Native::HasPreservedCapacityLayout(*target.Live)
                && Native::HasPreservedCapacityLayout(*target.Staged)
                && authoredRows.size() == 2
                && authoredRows[0].ProbabilityOfSpawn == 100.0f
                && authoredRows[0].MinimumQuantity == 1 && authoredRows[0].MaximumQuantity == 1
                && row.ProbabilityOfSpawn == 100.0f && row.ItemClassIndex == 21
                && authoredRows[0].ItemClassIndex != row.ItemClassIndex
                && (isClearCapsuleOverflow || isAntidoteOverflow)
                && uninserted == stackQuantity
                && preservedItem != nullptr
                && REPLAY_MAPPED_VALUE(SimpleItemDataBase, preservedItem,
                    decltype(SDK::FAuSimpleItem::ItemDataBase)) == _selectedItems[authoredRows[0].ItemClassIndex]
                && REPLAY_MAPPED_VALUE(SimpleItemCount, preservedItem,
                    decltype(SDK::FAuSimpleItem::Count)) == authoredRows[0].MinimumQuantity
                && Native::HasItemId(REPLAY_MAPPED_VALUE(SimpleItemId, preservedItem,
                    decltype(SDK::FAuSimpleItem::ItemId)));
            if (knownCapacityOverflow)
            {
                ++_capacityLimitedRows;
                return true;
            }
            SDK::FAuSimpleItem rejectedStack{};
            REPLAY_MAPPED_VALUE(SimpleItemDataBase, &rejectedStack,
                decltype(SDK::FAuSimpleItem::ItemDataBase)) = item;
            REPLAY_MAPPED_VALUE(SimpleItemCount, &rejectedStack,
                decltype(SDK::FAuSimpleItem::Count)) = stackQuantity;
            ReportInsertionFailure(target, placement, row, rejectedStack, uninserted);
            return Fail("staged inventory could not accept an entire loot row stack");
        }
        remaining -= stackQuantity;
    }
    return true;
}

/** Reports the exact rejected row and the native occupancy and filter state after insertion. */
void FoundableRegeneration::ReportInsertionFailure(const Target& target,
    const FoundablePlacement& placement, const FoundableLootRow& row,
    const SDK::FAuSimpleItem& stack, int32_t uninserted) const
{
    const auto& guid = placement.SpawnerGuid;
    const auto placementNumber = static_cast<std::size_t>(&placement - _definition.Placements.data()) + 1;
    const auto& slots = REPLAY_MAPPED_VALUE(StorageItems, target.Staged, decltype(SDK::FCrItemsStorageContainer::Items));
    _self->logger->Warn(_self,
        "Replay: insertion failed placement = %zu, guid = %08X-%08X-%08X-%08X, persistentId = %u, "
        "container = %s, lootRowItem = %ls, requested = %d, uninserted = %d, maxStack = %d, liveSlots = %d, stagedSlots = %d",
        placementNumber, guid[0], guid[1], guid[2], guid[3], target.PersistentId,
        target.UsesInputContainer ? "input" : "main", _definition.ItemClassPaths[row.ItemClassIndex],
        REPLAY_MAPPED_VALUE(SimpleItemCount, &stack, decltype(SDK::FAuSimpleItem::Count)),
        uninserted, REPLAY_MAPPED_VALUE(ItemMaxStack,
            REPLAY_MAPPED_VALUE(SimpleItemDataBase, &stack,
                decltype(SDK::FAuSimpleItem::ItemDataBase)),
            decltype(SDK::UAuItemDataBase::MaxStack)),
        REPLAY_MAPPED_VALUE(StorageItems, target.Live,
            decltype(SDK::FCrItemsStorageContainer::Items)).Num(), slots.Num());
    for (const auto& slot : slots)
    {
        const auto& filter = REPLAY_MAPPED_VALUE(StorageItemTypeFilter, &slot,
            decltype(SDK::FCrStorageItem::ItemTypeFilter));
        const auto& storedItem = REPLAY_MAPPED_VALUE(StorageItem, &slot,
            decltype(SDK::FCrStorageItem::Item));
        bool filterAcceptsItem = filter.Num() == 0;
        for (const auto* allowedItem : filter)
        {
            filterAcceptsItem |= allowedItem == REPLAY_MAPPED_VALUE(
                SimpleItemDataBase, &stack, decltype(SDK::FAuSimpleItem::ItemDataBase));
        }
        _self->logger->Warn(_self,
            "Replay: insertion slot id = %d, column = %d, row = %d, disabled = %d, filters = %d, "
            "filterAcceptsItem = %d, occupied = %d, count = %d, sameItem = %d",
            REPLAY_MAPPED_VALUE(StorageSlotId, &slot,
                decltype(SDK::FCrStorageItem::SlotID)).ID,
            REPLAY_MAPPED_VALUE(StorageColumn, &slot,
                decltype(SDK::FCrStorageItem::Column)),
            REPLAY_MAPPED_VALUE(StorageRow, &slot,
                decltype(SDK::FCrStorageItem::Row)),
            REPLAY_MAPPED_VALUE(StorageDisabled, &slot,
                decltype(SDK::FCrStorageItem::bIsDisabled)), filter.Num(),
            filterAcceptsItem, Native::HasItemId(REPLAY_MAPPED_VALUE(SimpleItemId,
                &storedItem, decltype(SDK::FAuSimpleItem::ItemId))),
            REPLAY_MAPPED_VALUE(SimpleItemCount, &storedItem,
                decltype(SDK::FAuSimpleItem::Count)),
            REPLAY_MAPPED_VALUE(SimpleItemDataBase, &storedItem,
                decltype(SDK::FAuSimpleItem::ItemDataBase))
                == REPLAY_MAPPED_VALUE(SimpleItemDataBase, &stack,
                    decltype(SDK::FAuSimpleItem::ItemDataBase)));
    }
}

/** Publishes the complete prepared batch and retains the original persistent entity identities. */
void FoundableRegeneration::Commit()
{
    if (!_prepared || _committed != 0)
    {
        return;
    }
    for (auto& target : _targets)
    {
        Native::Publish(*target.Live, *target.Staged, _storageType);
#ifdef _DEBUG
        _self->logger->Debug(_self, "Replay: restored foundable %08X-%08X-%08X-%08X persistentId = %u",
            target.SpawnerGuid[0], target.SpawnerGuid[1], target.SpawnerGuid[2], target.SpawnerGuid[3],
            target.PersistentId);
#endif
        ++_committed;
    }
}
}
