/**
 * Restores FE1 loot through the authoritative Mass inventory and native item operations.
 * CL-130045 bindings are resolved through ModLoader before staging any inventory.
 */
#include "ReplayFoundableRegeneration.h"

#ifdef MODLOADER_CLIENT_BUILD
#include <algorithm>
#include <new>
#include <string>

#include "plugin_interface.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "AuItems_classes.hpp"
#include "Chimera_classes.hpp"
#include "ChimeraMassCommon_classes.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#include "MassActors_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
/** Holds the matched Client function pointers and the checked live map layouts. */
struct ReplayFoundableRegeneration::Native
{
    using Storage = SDK::FCrItemsStorageContainer;
    using Entity = SDK::FMassEntityHandle;
    using FindObject = SDK::UObject*(__fastcall*)(SDK::UClass*, SDK::UObject*, const wchar_t*, bool);
    using FindPackage = SDK::UPackage*(__fastcall*)(SDK::UObject*, const wchar_t*);
    using LoadPackage = SDK::UPackage*(__fastcall*)(SDK::UPackage*, const wchar_t*, uint32_t, void*, const void*);
    using FullyLoad = void(__fastcall*)(SDK::UPackage*);
    using OwnershipMap = SDK::TMap<SDK::FCrMassPersistentEntityID, SDK::FCrFoundableEntitySpawnData>;
    using ExecutedSet = SDK::TSet<SDK::FGuid>;

    SDK::UCrMassSaveSubsystem* (__fastcall* GetSave)(const SDK::UWorld*) = nullptr;
    SDK::UCrMassPersistentIDSubsystem* (__fastcall* GetIds)(const SDK::UWorld*) = nullptr;
    SDK::UAuItemDataBaseSubsystem* (__fastcall* GetItems)(const SDK::UWorld*) = nullptr;
    bool (__fastcall* Valid)(const void*, Entity) = nullptr;
    bool (__fastcall* Built)(const void*, Entity) = nullptr;
    void* (__fastcall* Fragment)(const void*, Entity, const SDK::UScriptStruct*) = nullptr;
    SDK::UScriptStruct* (__fastcall* InventoryType)() = nullptr;
    SDK::UScriptStruct* (__fastcall* FoundableType)() = nullptr;
    SDK::UScriptStruct* (__fastcall* StorageType)() = nullptr;
    void (__fastcall* Initialize)(const SDK::UScriptStruct*, void*, int32_t) = nullptr;
    void (__fastcall* Copy)(const SDK::UScriptStruct*, void*, const void*, int32_t) = nullptr;
    void (__fastcall* Destroy)(const SDK::UScriptStruct*, void*, int32_t) = nullptr;
    void (__fastcall* Remove)(Storage*, SDK::FAuItemId, int32_t) = nullptr;
    int32_t (__fastcall* Merge)(Storage*, SDK::FAuSimpleItem, bool) = nullptr;
    void (__fastcall* InitializeSlots)(const void*, Storage*, int32_t, int32_t) = nullptr;
    void (__fastcall* AddSlot)(Storage*, SDK::FCrStorageItem&&) = nullptr;
    void (__fastcall* Dirty)(SDK::FFastArraySerializer*) = nullptr;
    SDK::FAuItemId (__fastcall* Generate)() = nullptr;
    void (__fastcall* Register)(SDK::UAuItemDataBaseSubsystem*, const SDK::UAuItemDataBase*) = nullptr;
    bool (__fastcall* WeakValid)(const SDK::FWeakObjectPtr*) = nullptr;
    FindObject FindObjectByName = nullptr;
    FindPackage FindPackageByName = nullptr;
    LoadPackage LoadItemPackage = nullptr;
    FullyLoad FullyLoadPackage = nullptr;
    int32_t OwnershipOffset = -1;
    int32_t ExecutedOffset = -1;

    /** Resolves a map key first, using the matched Client entry fingerprint as a fallback. */
    template<typename Function>
    static bool Bind(IPluginHookScanner* scanner, IPluginSelf* self, Function& function, const char* name, const char* pattern)
    {
        PluginScanRequest request = PLUGIN_SCAN_REQUEST_INIT;
        request.hookName = name;
        request.pattern = pattern;
        request.kind = PLUGIN_SCAN_FUNCTION_START;
        request.flags = PLUGIN_SCAN_FLAG_MAP_KEY;
        function = reinterpret_cast<Function>(scanner->Resolve(self, &request));
        return function != nullptr;
    }

    /** Resolves a private member with a CL-130045 candidate and checks its native storage size. */
    static bool BindField(IPluginHookScanner* scanner, IPluginSelf* self, const char* key, const char* type,
        const char* member, int32_t expectedOffset, uint32_t size, int32_t& offset)
    {
        const PluginFieldCandidate candidate{130045, expectedOffset, size, 0, nullptr};
        PluginFieldRequest request = PLUGIN_FIELD_REQUEST_INIT;
        request.key = key;
        request.className = type;
        request.member = member;
        request.flags = PLUGIN_FIELD_NATIVE;
        request.size = size;
        request.builtCL = PLUGIN_GAME_BUILT_CL;
        request.builtOffset = expectedOffset;
        request.candidates = &candidate;
        request.candidateCount = 1;
        PluginFieldResult result{};
        if (!scanner->ResolveField(self, &request, &result)
            || result.offset != expectedOffset || result.size != size)
        {
            return false;
        }
        offset = result.offset;
        return true;
    }

    /** Resolves the map owners, entity predicates and fragment-type accessors. */
    bool BindMass(IPluginSelf* self, IPluginHookScanner* scanner)
    {
        return Bind(scanner, self, GetSave, "UWorld::GetSubsystem<UCrMassSaveSubsystem>",
                "48 89 5C 24 08 57 48 83 EC 20 48 8D B9 F0 09 00 00 E8 0A 4B EA FF 80 3D 95 02 FE 06 00 48 8B D8")
            && Bind(scanner, self, GetIds, "UWorld::GetSubsystem<UCrMassPersistentIDSubsystem>",
                "48 89 5C 24 08 57 48 83 EC 20 48 8D B9 F0 09 00 00 E8 1A E3 FF FF 80 3D 05 FC DC 07 00 48 8B D8")
            && Bind(scanner, self, Valid, "FMassEntityManager::IsEntityValid",
                "48 89 5C 24 08 48 89 74 24 20 48 89 54 24 10 57 48 83 EC 20 48 8B DA 85 D2 74 75 0F B6 41 60 48")
            && Bind(scanner, self, Built, "FMassEntityManager::IsEntityBuilt",
                "48 89 5C 24 18 48 89 54 24 10 57 48 83 EC 40 48 8B DA 48 8B F9 E8 96 00 00 00 84 C0 75 4B 48 8D")
            && Bind(scanner, self, Fragment, "FMassEntityManager::InternalGetFragmentDataPtr",
                "48 89 5C 24 18 48 89 74 24 20 48 89 54 24 10 57 48 83 EC 30 49 8B F0 48 8B DA 48 8B F9 E8 2E 04")
            && Bind(scanner, self, InventoryType, "FCrInventoryFragment::StaticStruct",
                "48 83 EC 28 48 8B 05 C5 90 3C 07 48 85 C0 75 22 E8 8B 47 EC FF 48 8B D0 4C 8D 05 A9 68 44 05 48")
            && Bind(scanner, self, FoundableType, "FCrMassFoundableFragment::StaticStruct",
                "48 83 EC 28 48 8B 05 6D 97 3B 07 48 85 C0 75 22 E8 BB 3D EB FF 48 8B D0 4C 8D 05 01 09 45 05 48")
            && Bind(scanner, self, WeakValid, "FWeakObjectPtr::IsValid",
                "48 89 5C 24 18 56 48 83 EC 30 83 79 04 00 48 8B F1 0F 84 43 01 00 00 8B 19 85 DB 0F 88 39 01 00 00 48 8B 05 9C CD C8 0C");
    }

    /** Resolves construction, deep copying, removal, insertion and replication bookkeeping. */
    bool BindStorage(IPluginSelf* self, IPluginHookScanner* scanner)
    {
        return Bind(scanner, self, StorageType, "FCrItemsStorageContainer::StaticStruct",
                "48 83 EC 28 48 8B 05 4D 88 40 07 48 85 C0 75 22 E8 CB 66 F0 FF 48 8B D0 4C 8D 05 39 02 45 05 48")
            && Bind(scanner, self, Initialize, "UScriptStruct::InitializeStruct",
                "40 53 55 56 57 41 54 41 55 48 81 EC 88 00 00 00 48 8B 05 E9 4E CD 0C 48 33 C4 48 89 44 24 70 45")
            && Bind(scanner, self, Copy, "UScriptStruct::CopyScriptStruct",
                "44 89 4C 24 20 4C 89 44 24 18 48 89 54 24 10 53 55 56 41 55 41 56 48 83 EC 70 41 8B F1 4D 8B F0")
            && Bind(scanner, self, Destroy, "UScriptStruct::DestroyStruct",
                "4C 8B DC 55 56 41 55 48 81 EC B0 00 00 00 48 8B 05 8B 4B CE 0C 48 33 C4 48 89 84 24 80 00 00 00")
            && Bind(scanner, self, Remove, "FCrItemsStorageContainer::RemoveItem",
                "48 89 5C 24 18 48 89 6C 24 20 57 48 83 EC 60 41 8B E8 48 8B F9 E8 A6 65 FE FF 48 63 D8 83 FB FF")
            && Bind(scanner, self, Merge, "FCrItemsStorageContainer::MergeOrAddItem",
                "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57 48 83 EC 50 8B 81 10 01")
            && Bind(scanner, self, InitializeSlots, "UCrFoundableInitializationObserver::InitializeInventorySlots",
                "44 89 4C 24 20 44 89 44 24 18 55 53 56 57 41 55 41 56 41 57 48 8D 6C 24 B0 48 81 EC 50 01 00 00 48 8B F2 45 8B F0 45 0F AF F1 48 8D 55 40 33 FF 48 8B CE 45 8B F9 89 7C 24 54 45 8B E8 44 89 74 24 58 E8 F9")
            && Bind(scanner, self, AddSlot, "FCrItemsStorageContainer::AddSlot",
                "4C 8B DC 49 89 5B 08 49 89 6B 10 49 89 73 18 57 41 56 41 57 48 83 EC 50 48 8D 99 08 01 00 00 48 8B F9 48 8B 0B 48 8B F2")
            && Bind(scanner, self, Dirty, "FFastArraySerializer::MarkArrayDirty",
                "48 89 5C 24 08 57 48 83 EC 30 8B 41 08 33 FF 48 8B D9 3B 41 34 74 3A E8 54 34 76 FB 8B 43 0C 48");
    }

    /** Resolves the native item database and identity generator used during preparation. */
    bool BindItems(IPluginSelf* self, IPluginHookScanner* scanner)
    {
        return Bind(scanner, self, GetItems, "UWorld::GetSubsystem<UAuItemDataBaseSubsystem>",
                "48 89 5C 24 08 57 48 83 EC 20 48 8D B9 F0 09 00 00 E8 DA 36 46 FF 80 3D D5 81 07 07 00 48 8B D8")
            && Bind(scanner, self, Register, "UAuItemDataBaseSubsystem::AddItemDataBase",
                "40 53 48 83 EC 60 48 63 41 38 48 8D 59 30 48 8B 49 30 4C 8D 04 C1 49 3B C8 74 29 0F 1F 44 00 00")
            && Bind(scanner, self, Generate, "FAuItemId::Generate",
                "40 53 48 83 EC 30 48 8B D9 48 8D 4C 24 20 E8 DD 4A BE FA 0F 10 00 48 8B C3 0F 11 03 48 83 C4 30");
    }

    /** Resolves all contracts once, under a positive Client build guard. */
    bool BindAll(IPluginSelf* self, IPluginHookScanner* scanner)
    {
        return BindMass(self, scanner) && BindStorage(self, scanner) && BindItems(self, scanner)
            && BindField(scanner, self, "UCrMassSaveSubsystem::FoundableEntitiesSpawnData",
                "UCrMassSaveSubsystem", "FoundableEntitiesSpawnData", 0xE0,
                sizeof(OwnershipMap), OwnershipOffset)
            && BindField(scanner, self, "UCrMassSaveSubsystem::ExecutedSpawnersGuids",
                "UCrMassSaveSubsystem", "ExecutedSpawnersGuids", 0x1D0,
                sizeof(ExecutedSet), ExecutedOffset);
    }

    /** Reads the loader's targeted package and object lookup entry points at runtime. */
    bool BindAssetLookup(const IPluginEngineEvents& engine)
    {
        if (!engine.GetStaticFindObjectByNameAddress || !engine.GetFindPackageAddress
            || !engine.GetLoadPackageAddress || !engine.GetPackageFullyLoadAddress)
        {
            return false;
        }
        FindObjectByName = reinterpret_cast<FindObject>(engine.GetStaticFindObjectByNameAddress());
        FindPackageByName = reinterpret_cast<FindPackage>(engine.GetFindPackageAddress());
        LoadItemPackage = reinterpret_cast<LoadPackage>(engine.GetLoadPackageAddress());
        FullyLoadPackage = reinterpret_cast<FullyLoad>(engine.GetPackageFullyLoadAddress());
        return FindObjectByName && FindPackageByName && LoadItemPackage && FullyLoadPackage;
    }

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
        return first.ID == second.ID;
    }

    /** Tests whether a native item ID contains a generated identity. */
    static bool HasItemId(const SDK::FAuItemId& itemId)
    {
        const auto& guid = itemId.Handle;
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

    /** Validates one candidate as a stackable native Gem of its catalog category. */
    static SDK::UAuItemDataBase* GetGemDefault(SDK::UClass* itemClass, SDK::UClass* itemBase,
        SDK::UClass* gemBase, ReplayLemCategory category)
    {
        if (!itemClass || !itemBase || !gemBase || !itemClass->IsSubclassOf(itemBase)
            || !itemClass->IsSubclassOf(gemBase))
        {
            return nullptr;
        }
        auto* object = itemClass->ClassDefaultObject;
        if (!object || object->Class != itemClass)
        {
            return nullptr;
        }
        auto* item = static_cast<SDK::UAuItemDataBase*>(object);
        auto expectedType = SDK::EUIItemType::None;
        switch (category)
        {
        case ReplayLemCategory::Survival:
            expectedType = SDK::EUIItemType::GemSurvival;
            break;
        case ReplayLemCategory::Movement:
            expectedType = SDK::EUIItemType::GemMovement;
            break;
        case ReplayLemCategory::Combat:
            expectedType = SDK::EUIItemType::GemCombat;
            break;
        default:
            return nullptr;
        }
        return item->UIItemType == expectedType && item->MaxStack > 0 ? item : nullptr;
    }

    /** Loads only the package named by an authored item path and returns its generated class. */
    SDK::UClass* LoadItemClass(const wchar_t* path, SDK::UClass* classClass) const
    {
        const std::wstring objectPath(path);
        const auto separator = objectPath.find_last_of(L'.');
        const auto packagePath = objectPath.substr(0, separator);
        auto* package = FindPackageByName(nullptr, packagePath.c_str());
        if (package)
        {
            FullyLoadPackage(package);
        }
        else
        {
            package = LoadItemPackage(nullptr, packagePath.c_str(), 0, nullptr, nullptr);
        }
        return package ? static_cast<SDK::UClass*>(FindObjectByName(
            classClass, package, path + separator + 1, false)) : nullptr;
    }

    /** Checks whether a serializer belongs to an actor representation that may still be in use. */
    bool HasResidentRepresentation(const void* manager, Entity entity, const SDK::UScriptStruct* actorType,
        const Storage& storage) const
    {
        const auto* actor = static_cast<const SDK::FMassActorFragment*>(Fragment(manager, entity, actorType));
        return WeakValid(&storage.Owner) || (actor && WeakValid(&actor->Actor));
    }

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

    /** Maps an observed owning GUID to its source catalog without merging save-derived rows with authored loot. */
    static bool FindTargetIndex(const SDK::FGuid& spawnerGuid, std::size_t& targetIndex,
        bool& isAmmunitionBox)
    {
        const auto placement = std::ranges::find_if(ReplayFoundableCatalog::Placements,
            [&spawnerGuid](const auto& candidate) { return Matches(spawnerGuid, candidate.SpawnerGuid); });
        if (placement != ReplayFoundableCatalog::Placements.end())
        {
            targetIndex = static_cast<std::size_t>(placement - ReplayFoundableCatalog::Placements.begin());
            isAmmunitionBox = false;
            return true;
        }
        const auto ammunitionBox = std::ranges::find_if(ReplayFoundableCatalog::ObservedAmmunitionBoxes,
            [&spawnerGuid](const auto& candidate) { return Matches(spawnerGuid, candidate.SpawnerGuid); });
        if (ammunitionBox == ReplayFoundableCatalog::ObservedAmmunitionBoxes.end())
        {
            return false;
        }
        targetIndex = ReplayFoundableCatalog::Placements.size()
            + static_cast<std::size_t>(ammunitionBox - ReplayFoundableCatalog::ObservedAmmunitionBoxes.begin());
        isAmmunitionBox = true;
        return true;
    }

    /** Confirms the saved ID still maps in both directions to this built entity. */
    bool ResolveHandle(SDK::UCrMassPersistentIDSubsystem& ids,
        const SDK::FCrMassPersistentEntityID& key, const void* manager, Entity& handle) const
    {
        if (key.ID == 0)
        {
            return false;
        }
        auto match = ids.IDHandleMap.Find(key, SamePersistentId);
        if (match == end(ids.IDHandleMap))
        {
            return false;
        }
        handle = (*match).Value();
        auto reverse = ids.HandleIDMap.Find(handle, SameHandle);
        return reverse != end(ids.HandleIDMap) && (*reverse).Value().ID == key.ID
            && Valid(manager, handle) && Built(manager, handle);
    }

    /** Retains the native replication identities and dirty keys of the copied slot elements. */
    static void CopySlotReplicationState(Storage& destination, const Storage& source)
    {
        for (int32_t index = 0; index < source.Items.Num(); ++index)
        {
            auto& destinationSlot = destination.Items[index];
            const auto& sourceSlot = source.Items[index];
            static_cast<SDK::FFastArraySerializerItem&>(destinationSlot) = sourceSlot;
            static_cast<SDK::FFastArraySerializerItem&>(destinationSlot.Item) = sourceSlot.Item;
        }
    }

    /** Checks the enabled, unrestricted native slot shape for the two undersized loot boxes. */
    static bool IsLootBoxSlot(const SDK::FCrStorageItem& slot, int32_t column)
    {
        return slot.Column == column && slot.Row == 0 && slot.OwnerSlot.ID == -1
            && !slot.bIsDisabled && slot.ItemTypeFilter.Num() == 0;
    }

    /** Appends column one from a native scratch grid while keeping the original staged slot. */
    bool EnsureSecondLootBoxColumn(Storage& staged, const SDK::UScriptStruct* type) const
    {
        const auto count = staged.Items.Num();
        if ((count != 1 && count != 2) || !IsLootBoxSlot(staged.Items[0], 0))
        {
            return false;
        }
        if (count == 2)
        {
            return IsLootBoxSlot(staged.Items[1], 1)
                && staged.Items[0].SlotID.ID != staged.Items[1].SlotID.ID;
        }

        alignas(Storage) std::byte scratchBytes[sizeof(Storage)];
        auto* scratch = reinterpret_cast<Storage*>(scratchBytes);
        Initialize(type, scratch, 1);
        // The matched observer lambda has no captured state and only uses its storage and dimensions.
        InitializeSlots(nullptr, scratch, 1, 2);
        const bool validSlot = scratch->Items.Num() == 2 && IsLootBoxSlot(scratch->Items[1], 1)
            && scratch->Items[1].SlotID.ID != staged.Items[0].SlotID.ID;
        if (validSlot)
        {
            auto& secondSlot = scratch->Items[1];
            secondSlot.ReplicationID = -1;
            secondSlot.ReplicationKey = -1;
            AddSlot(&staged, static_cast<SDK::FCrStorageItem&&>(secondSlot));
        }
        Destroy(type, scratch, 1);
        return validSlot && staged.Items.Num() == 2 && IsLootBoxSlot(staged.Items[1], 1);
    }

    /** Copies reflected contents while retaining live serializer internals and its transient owner. */
    void Publish(Storage& live, Storage& staged, const SDK::UScriptStruct* storageType) const
    {
        const auto owner = live.Owner;
        Copy(storageType, &live, &staged, 1);
        live.Owner = owner;
        CopySlotReplicationState(live, staged);
        live.IDCounter = staged.IDCounter;
        live.ArrayReplicationKey = staged.ArrayReplicationKey;
        Dirty(&live);
    }
};

ReplayFoundableRegeneration::Native ReplayFoundableRegeneration::_bindings{};

/** Resolves Client-only contracts while the v72 scan session is active. */
bool ReplayFoundableRegeneration::ResolveBindings(IPluginSelf* self, IPluginHookScanner* scanner)
{
    return _bindings.BindAll(self, scanner);
}

/** Initializes independent RNG state and records the beginning of batch work. */
ReplayFoundableRegeneration::ReplayFoundableRegeneration(IPluginSelf* self)
    : _self(self), _random(std::random_device{}()), _started(std::chrono::steady_clock::now())
{
}

/** Destroys only the temporary inventories and reports counts for this attempt. */
ReplayFoundableRegeneration::~ReplayFoundableRegeneration()
{
    for (auto& target : _targets)
    {
        if (target.Staged)
        {
            _native->Destroy(_storageType, target.Staged, 1);
            ::operator delete(target.Staged);
        }
    }
    const auto elapsed = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - _started).count();
    _self->logger->Info(_self,
        "Replay: FE1 foundables catalog=%zu targets=%zu resolved=%zu previously-empty=%zu "
        "previously-nonempty=%zu confirmed-partial=%zu regenerated=%zu empty-row-exclusions=%zu "
        "item-classes=%zu lem-rows-selected=%zu ammo-boxes-restored=%zu generated-stacks=%zu failures=%zu elapsed-ms=%.2f",
        ReplayFoundableCatalog::ConsideredCount, _targets.size(), _resolved, _empty,
        _withRemainingLoot, _partiallyLooted, _committed,
        ReplayFoundableCatalog::CurrentEmptyRowExclusionCount,
        _classesResolved, _lemRowsSelected, _ammunitionBoxesRestored, _generatedStacks, _failures, elapsed);
}

/** Records the validation failure and returns false to the reset coordinator. */
bool ReplayFoundableRegeneration::Fail(const char* reason)
{
    ++_failures;
    _self->logger->Warn(_self, "Replay: FE1 foundable reset denied: %s", reason);
    return false;
}

/** Resolves all data and exercises native removal and insertion before commit. */
bool ReplayFoundableRegeneration::Prepare(SDK::UWorld* world, void* entityManager)
{
    if (!world || !entityManager)
    {
        return Fail("authoritative world or Mass entity manager is unavailable");
    }
    if (!_bindings.BindAssetLookup(*_self->hooks->Engine))
    {
        return Fail("targeted item package and class lookup are unavailable");
    }
    _native = &_bindings;
    _storageType = _native->StorageType();
    if (!_storageType || _storageType->Size != sizeof(SDK::FCrItemsStorageContainer)
        || _storageType->MinAlignment != alignof(SDK::FCrItemsStorageContainer))
    {
        return Fail("native storage layout differs from the Client SDK");
    }
    if (!ResolveItems(world) || !ResolveTargets(world, entityManager))
    {
        return false;
    }
    for (std::size_t index = 0; index < ReplayFoundableCatalog::Placements.size(); ++index)
    {
        if (!PrepareTarget(_targets[index], ReplayFoundableCatalog::Placements[index]))
        {
            return false;
        }
    }
    for (std::size_t index = 0; index < ReplayFoundableCatalog::ObservedAmmunitionBoxes.size(); ++index)
    {
        const auto targetIndex = ReplayFoundableCatalog::Placements.size() + index;
        if (!PrepareAmmunitionTarget(_targets[targetIndex],
            ReplayFoundableCatalog::ObservedAmmunitionBoxes[index]))
        {
            return false;
        }
    }
    _prepared = true;
    return true;
}

/** Loads the targeted cooked definitions before borrowing any Mass fragment pointers. */
bool ReplayFoundableRegeneration::ResolveItems(SDK::UWorld* world)
{
    auto* itemDatabase = _native->GetItems(world);
    auto* classClass = static_cast<SDK::UClass*>(_native->FindObjectByName(
        nullptr, nullptr, L"/Script/CoreUObject.Class", false));
    auto* itemBase = static_cast<SDK::UClass*>(_native->FindObjectByName(
        classClass, nullptr, L"/Script/AuItems.AuItemDataBase", false));
    if (!itemDatabase || !classClass || !itemBase)
    {
        return Fail("authoritative item database or native item base is unavailable");
    }
    for (std::size_t index = 0; index < _items.size(); ++index)
    {
        auto* itemClass = _native->LoadItemClass(ReplayFoundableCatalog::ItemClassPaths[index], classClass);
        _items[index] = Native::GetItemDefault(itemClass, itemBase);
        if (!_items[index] || _items[index]->UIItemType == SDK::EUIItemType::BlueprintItem
            || _items[index]->MaxStack <= 0)
        {
            return Fail("authored item CDO or effective native MaxStack failed validation");
        }
        _native->Register(itemDatabase, _items[index]);
        ++_classesResolved;
    }
    _selectedItems = _items;
#ifdef _DEBUG
    _selectedLemPaths = ReplayFoundableCatalog::ItemClassPaths;
    _gemFallbackRows.fill(false);
#endif
    auto* gemBase = static_cast<SDK::UClass*>(_native->FindObjectByName(
        classClass, nullptr, L"/Script/Chimera.CrGemItemData", false));
    return PrepareGemReplacements(classClass, itemBase, gemBase, itemDatabase);
}

/** Resolves tier-matched FE1 Gem rows while retaining authored items if no candidate validates. */
bool ReplayFoundableRegeneration::PrepareGemReplacements(SDK::UClass* classClass, SDK::UClass* itemBase,
    SDK::UClass* gemBase, SDK::UAuItemDataBaseSubsystem* itemDatabase)
{
    if (!gemBase)
    {
#ifdef _DEBUG
        for (const auto& authoredRow : AuthoredGemRows)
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
void ReplayFoundableRegeneration::PrepareGemTier(ReplayLemTier tier, SDK::UClass* classClass,
    SDK::UClass* itemBase, SDK::UClass* gemBase, SDK::UAuItemDataBaseSubsystem* itemDatabase)
{
    std::array<std::size_t, ReplayLemCatalog::EligibleDefinitions.size()> candidates{};
    std::size_t candidateCount = 0;
    for (std::size_t index = 0; index < ReplayLemCatalog::EligibleDefinitions.size(); ++index)
    {
        if (ReplayLemCatalog::EligibleDefinitions[index].Tier == tier)
        {
            candidates[candidateCount++] = index;
        }
    }
    std::shuffle(candidates.begin(), candidates.begin() + candidateCount, _random);
    std::size_t nextCandidate = 0;
    for (const auto& authoredRow : AuthoredGemRows)
    {
        if (authoredRow.Tier != tier)
        {
            continue;
        }
        bool selected = false;
        while (nextCandidate < candidateCount)
        {
            const auto& definition = ReplayLemCatalog::EligibleDefinitions[candidates[nextCandidate++]];
            auto* itemClass = _native->LoadItemClass(definition.ItemClassPath, classClass);
            auto* item = Native::GetGemDefault(itemClass, itemBase, gemBase, definition.Category);
            if (!item)
            {
                continue;
            }
            _selectedItems[authoredRow.ItemClassIndex] = item;
            _native->Register(itemDatabase, item);
            ++_lemRowsSelected;
            selected = true;
#ifdef _DEBUG
            _selectedLemPaths[authoredRow.ItemClassIndex] = definition.ItemClassPath;
#endif
            break;
        }
#ifdef _DEBUG
        _gemFallbackRows[authoredRow.ItemClassIndex] = !selected;
#endif
    }
}

#ifdef _DEBUG
/** Emits one bounded record per authored FE1 Gem row, including authored fallback status. */
void ReplayFoundableRegeneration::LogGemSelectionDiagnostics() const
{
    for (const auto& authoredRow : AuthoredGemRows)
    {
        _self->logger->Debug(_self,
            "Replay: FE1 LEM selection original=%ls selected=%ls tier=%u fallback-authored=%s",
            ReplayFoundableCatalog::ItemClassPaths[authoredRow.ItemClassIndex],
            _selectedLemPaths[authoredRow.ItemClassIndex], static_cast<unsigned int>(authoredRow.Tier),
            _gemFallbackRows[authoredRow.ItemClassIndex] ? "yes" : "no");
    }
}
#endif

/** Reads the live ownership map and borrows only fully validated nonresident inventories. */
bool ReplayFoundableRegeneration::ResolveTargets(SDK::UWorld* world, void* entityManager)
{
    auto* save = _native->GetSave(world);
    auto* ids = _native->GetIds(world);
    auto* foundableType = _native->FoundableType();
    auto* inventoryType = _native->InventoryType();
    auto* actorType = static_cast<SDK::UScriptStruct*>(_native->FindObjectByName(
        nullptr, nullptr, L"/Script/MassActors.MassActorFragment", false));
    if (!save || !ids || !foundableType || !inventoryType || !actorType)
    {
        return Fail("authoritative Mass subsystem or fragment types are unavailable");
    }
    const auto* saveBytes = reinterpret_cast<const std::byte*>(save);
    const auto& owners = *reinterpret_cast<const Native::OwnershipMap*>(saveBytes + _native->OwnershipOffset);
    const auto& executed = *reinterpret_cast<const Native::ExecutedSet*>(saveBytes + _native->ExecutedOffset);
    for (const auto& entry : owners)
    {
        if (!ResolveTargetEntry(entry.Key(), entry.Value().OwningSpawnerGuid, entityManager, *ids,
            foundableType, inventoryType, actorType, &executed))
        {
            return false;
        }
    }
    return _resolved == _targets.size() || Fail("one or more supported GUIDs have no live persistent inventory");
}

/** Resolves one GUID-matched entity and borrows only its validated nonresident inventory. */
bool ReplayFoundableRegeneration::ResolveTargetEntry(const SDK::FCrMassPersistentEntityID& persistentId,
    const SDK::FGuid& spawnerGuid, void* entityManager, SDK::UCrMassPersistentIDSubsystem& ids,
    SDK::UScriptStruct* foundableType, SDK::UScriptStruct* inventoryType,
    SDK::UScriptStruct* actorType, const void* executedSet)
{
    std::size_t targetIndex = 0;
    bool isAmmunitionBox = false;
    if (!Native::FindTargetIndex(spawnerGuid, targetIndex, isAmmunitionBox))
    {
        return true;
    }
    const auto& expectedGuid = isAmmunitionBox
        ? ReplayFoundableCatalog::ObservedAmmunitionBoxes[
            targetIndex - ReplayFoundableCatalog::Placements.size()].SpawnerGuid
        : ReplayFoundableCatalog::Placements[targetIndex].SpawnerGuid;
    auto& target = _targets[targetIndex];
    SDK::FMassEntityHandle handle{};
    if (target.Live || !_native->ResolveHandle(ids, persistentId, entityManager, handle))
    {
        return Fail("duplicate or invalid persistent identity for a supported GUID");
    }
    const auto* foundable = static_cast<const SDK::FCrMassFoundableFragment*>(
        _native->Fragment(entityManager, handle, foundableType));
    auto* inventory = static_cast<SDK::FCrInventoryFragment*>(
        _native->Fragment(entityManager, handle, inventoryType));
    const auto& executed = *static_cast<const Native::ExecutedSet*>(executedSet);
    if (!foundable || !inventory || !Native::Matches(foundable->OwningSpawnerGuid, expectedGuid)
        || !Native::WasExecuted(executed, expectedGuid))
    {
        return Fail("foundable template ownership, executed marker or inventory validation failed");
    }
    target.UsesInputContainer = !isAmmunitionBox
        && inventory->InputInventoryContainer.Items.Num() > 0;
    auto& storage = target.UsesInputContainer
        ? inventory->InputInventoryContainer : inventory->MainInventoryContainer;
    if (_native->HasResidentRepresentation(entityManager, handle, actorType, storage))
    {
        return Fail("foundable still has a resident storage representation");
    }
    target.Live = &storage;
    target.PersistentId = persistentId.ID;
    target.SpawnerGuid = expectedGuid;
    target.IsAmmunitionBox = isAmmunitionBox;
    ++_resolved;
    return true;
}

/** Copies the native slot data into independent storage and performs the planned replacement. */
bool ReplayFoundableRegeneration::PrepareTarget(Target& target, const ReplayFoundableCatalog::Placement& placement)
{
    const auto previouslyNonempty = _withRemainingLoot;
    if (!StageTargetInventory(target))
    {
        return false;
    }
    if (_withRemainingLoot != previouslyNonempty && HasAuthoredLootShortfall(*target.Live, placement))
    {
        ++_partiallyLooted;
    }
    if (placement.RequiresSecondColumn && (target.UsesInputContainer
        || !_native->EnsureSecondLootBoxColumn(*target.Staged, _storageType)))
    {
        return Fail("undersized Lootbox_C does not have the expected native slot layout");
    }
    for (const auto& row : ReplayFoundableCatalog::GetLootRows(placement))
    {
        if (!InsertLootRow(target, placement, row))
        {
            return false;
        }
    }
    for (const auto& slot : target.Staged->Items)
    {
        _generatedStacks += slot.Item.Count > 0;
    }
    return true;
}

/** Stages one observed two-stack ammunition inventory from its fixed save-derived template. */
bool ReplayFoundableRegeneration::PrepareAmmunitionTarget(Target& target,
    const ReplayFoundableCatalog::ObservedAmmunitionBox& ammunitionBox)
{
    if (!StageTargetInventory(target))
    {
        return false;
    }
    for (const auto& observedStack : ammunitionBox.Stacks)
    {
        if (!InsertObservedStack(target, observedStack))
        {
            return false;
        }
    }
    for (const auto& slot : target.Staged->Items)
    {
        _generatedStacks += slot.Item.Count > 0;
    }
    return true;
}

/** Deep-copies the native inventory and clears only its independent staging copy. */
bool ReplayFoundableRegeneration::StageTargetInventory(Target& target)
{
    target.Staged = static_cast<SDK::FCrItemsStorageContainer*>(
        ::operator new(sizeof(SDK::FCrItemsStorageContainer), std::nothrow));
    if (!target.Staged)
    {
        return Fail("could not allocate staging storage");
    }
    _native->Initialize(_storageType, target.Staged, 1);
    _native->Copy(_storageType, target.Staged, target.Live, 1);
    Native::CopySlotReplicationState(*target.Staged, *target.Live);
    target.Staged->Owner.ObjectIndex = -1;
    target.Staged->Owner.ObjectSerialNumber = 0;
    target.Staged->IDCounter = target.Live->IDCounter;
    target.Staged->ArrayReplicationKey = target.Live->ArrayReplicationKey;
    return RemoveStoredItems(*target.Staged) || Fail("native removal did not clear the staged inventory");
}

/** Inserts one observed ammunition stack only when its item and capacity contracts validate. */
bool ReplayFoundableRegeneration::InsertObservedStack(Target& target,
    const ReplayFoundableCatalog::ObservedStack& observedStack)
{
    if (observedStack.ItemClassIndex >= _items.size())
    {
        return Fail("observed ammunition template references an invalid native item index");
    }
    auto* item = _items[observedStack.ItemClassIndex];
    if (!item || item->MaxStack <= 0 || observedStack.Quantity <= 0)
    {
        return Fail("observed ammunition item or effective native MaxStack is invalid");
    }
    int remaining = observedStack.Quantity;
    while (remaining > 0)
    {
        const int stackQuantity = remaining < item->MaxStack ? remaining : item->MaxStack;
        std::int32_t uninserted = 0;
        if (!InsertNativeStack(target, item, stackQuantity, uninserted))
        {
            return Fail("native ammunition item ID generator returned an empty identity");
        }
        if (uninserted != 0)
        {
            _self->logger->Warn(_self,
                "Replay: FE1 ammunition insertion failed guid=%08X-%08X-%08X-%08X persistent-id=%u "
                "item=%ls requested=%d uninserted=%d max-stack=%d slots=%d",
                target.SpawnerGuid[0], target.SpawnerGuid[1], target.SpawnerGuid[2], target.SpawnerGuid[3],
                target.PersistentId, ReplayFoundableCatalog::ItemClassPaths[observedStack.ItemClassIndex],
                stackQuantity, uninserted, item->MaxStack, target.Staged->Items.Num());
            return Fail("native inventory capacity rejected an observed ammunition stack");
        }
        remaining -= stackQuantity;
    }
    return true;
}

/** Gives each bounded native stack a fresh item identity and uses native slot/filter handling. */
bool ReplayFoundableRegeneration::InsertNativeStack(Target& target, SDK::UAuItemDataBase* item,
    int quantity, std::int32_t& uninserted)
{
    if (!item || item->MaxStack <= 0 || quantity <= 0 || quantity > item->MaxStack)
    {
        return false;
    }
    SDK::FAuSimpleItem stack{};
    stack.ReplicationID = -1;
    stack.ReplicationKey = -1;
    stack.MostRecentArrayReplicationKey = -1;
    stack.ItemId = _native->Generate();
    stack.ItemDataBase = item;
    stack.Count = quantity;
    if (!Native::HasItemId(stack.ItemId))
    {
        return false;
    }
    uninserted = _native->Merge(target.Staged, stack, false);
    return true;
}

/** Detects a guaranteed loot shortfall without assuming a previous variable roll's value. */
bool ReplayFoundableRegeneration::HasAuthoredLootShortfall(const SDK::FCrItemsStorageContainer& storage,
    const ReplayFoundableCatalog::Placement& placement) const
{
    std::array<std::int64_t, ReplayFoundableCatalog::ItemClassPaths.size()> required{};
    for (const auto& row : ReplayFoundableCatalog::GetLootRows(placement))
    {
        if (row.ProbabilityOfSpawn >= 100.0f)
        {
            required[row.ItemClassIndex] += row.MinimumQuantity;
        }
    }
    for (const auto& slot : storage.Items)
    {
        const auto item = std::ranges::find(_items, slot.Item.ItemDataBase);
        if (item != _items.end())
        {
            required[item - _items.begin()] -= slot.Item.Count;
        }
    }
    return std::ranges::any_of(required, [](std::int64_t count) { return count > 0; });
}

/** Uses full-stack native removal, preserving each existing slot and its restrictions. */
bool ReplayFoundableRegeneration::RemoveStoredItems(SDK::FCrItemsStorageContainer& storage)
{
    bool hadLoot = false;
    for (auto& slot : storage.Items)
    {
        if (slot.Item.Count == 0 && !slot.Item.ItemDataBase && !Native::HasItemId(slot.Item.ItemId))
        {
            continue;
        }
        if (slot.Item.Count <= 0 || !slot.Item.ItemDataBase || !Native::HasItemId(slot.Item.ItemId))
        {
            return false;
        }
        hadLoot = true;
        _native->Remove(&storage, slot.Item.ItemId, slot.Item.Count);
        if (slot.Item.Count || slot.Item.ItemDataBase || Native::HasItemId(slot.Item.ItemId))
        {
            return false;
        }
    }
    _withRemainingLoot += hadLoot;
    _empty += !hadLoot;
    return true;
}

/** Rolls one final stack, obtains its native identity and inserts it into the stage. */
bool ReplayFoundableRegeneration::InsertLootRow(Target& target, const ReplayFoundableCatalog::Placement& placement,
    const ReplayFoundableCatalog::LootRow& row)
{
    if (row.ProbabilityOfSpawn < 100.0f
        && std::uniform_real_distribution<float>(0.0f, 100.0f)(_random) >= row.ProbabilityOfSpawn)
    {
        return true;
    }
    auto* item = _selectedItems[row.ItemClassIndex];
    const int quantity = std::uniform_int_distribution<int>(row.MinimumQuantity, row.MaximumQuantity)(_random);
    if (!item || item->MaxStack <= 0 || quantity <= 0)
    {
        return Fail("authored loot item or effective native MaxStack is invalid");
    }
    int remaining = quantity;
    while (remaining > 0)
    {
        const int stackQuantity = remaining < item->MaxStack ? remaining : item->MaxStack;
        std::int32_t uninserted = 0;
        if (!InsertNativeStack(target, item, stackQuantity, uninserted))
        {
            return Fail("the native item ID generator returned an empty identity");
        }
        if (uninserted != 0)
        {
            SDK::FAuSimpleItem rejectedStack{};
            rejectedStack.ItemDataBase = item;
            rejectedStack.Count = stackQuantity;
            ReportInsertionFailure(target, placement, row, rejectedStack, uninserted);
            return Fail("staged inventory could not accept an entire authored stack");
        }
        remaining -= stackQuantity;
    }
    return true;
}

/** Reports the exact rejected row and the native occupancy and filter state after insertion. */
void ReplayFoundableRegeneration::ReportInsertionFailure(const Target& target,
    const ReplayFoundableCatalog::Placement& placement, const ReplayFoundableCatalog::LootRow& row,
    const SDK::FAuSimpleItem& stack, int32_t uninserted) const
{
    const auto& guid = placement.SpawnerGuid;
    const auto placementNumber = static_cast<std::size_t>(&placement - ReplayFoundableCatalog::Placements.data()) + 1;
    const auto& slots = target.Staged->Items;
    _self->logger->Warn(_self,
        "Replay: FE1 insertion failed placement=%zu guid=%08X-%08X-%08X-%08X persistent-id=%u "
        "container=%s authored-source-item=%ls requested=%d uninserted=%d max-stack=%d live-slots=%d staged-slots=%d",
        placementNumber, guid[0], guid[1], guid[2], guid[3], target.PersistentId,
        target.UsesInputContainer ? "input" : "main", ReplayFoundableCatalog::ItemClassPaths[row.ItemClassIndex],
        stack.Count, uninserted, stack.ItemDataBase->MaxStack, target.Live->Items.Num(), slots.Num());
    for (const auto& slot : slots)
    {
        bool filterAcceptsItem = slot.ItemTypeFilter.Num() == 0;
        for (const auto* allowedItem : slot.ItemTypeFilter)
        {
            filterAcceptsItem |= allowedItem == stack.ItemDataBase;
        }
        _self->logger->Warn(_self,
            "Replay: FE1 insertion slot id=%d column=%d row=%d disabled=%d filters=%d "
            "filter-accepts-item=%d occupied=%d count=%d same-item=%d",
            slot.SlotID.ID, slot.Column, slot.Row, slot.bIsDisabled, slot.ItemTypeFilter.Num(),
            filterAcceptsItem, Native::HasItemId(slot.Item.ItemId), slot.Item.Count,
            slot.Item.ItemDataBase == stack.ItemDataBase);
    }
}

/** Publishes the complete prepared batch and retains the original persistent entity identities. */
void ReplayFoundableRegeneration::Commit()
{
    if (!_prepared || _committed != 0)
    {
        return;
    }
    for (auto& target : _targets)
    {
        _native->Publish(*target.Live, *target.Staged, _storageType);
        _ammunitionBoxesRestored += target.IsAmmunitionBox;
#ifdef _DEBUG
        _self->logger->Debug(_self, "Replay: restored FE1 foundable %08X-%08X-%08X-%08X persistent-id=%u",
            target.SpawnerGuid[0], target.SpawnerGuid[1], target.SpawnerGuid[2], target.SpawnerGuid[3],
            target.PersistentId);
#endif
        ++_committed;
    }
}
}
#endif
