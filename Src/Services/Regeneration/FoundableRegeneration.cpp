/**
 * Restores loot through the authoritative Mass inventory and native item operations.
 * CL-130045 bindings are resolved through ModLoader before staging any inventory.
 */
#include "FoundableRegeneration.h"
#include "Services/Loot/LemSelection.h"
#include "Native/NativeApi.h"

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
/** Implements inventory staging and identity checks using the matched Client API. */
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
    static bool HasResidentRepresentation(const void* manager, Entity entity, const SDK::UScriptStruct* actorType,
        const Storage& storage)
    {
        const auto* actor = static_cast<const SDK::FMassActorFragment*>(NativeApi::Functions().FoundableFragment(manager, entity, actorType));
        return NativeApi::Functions().FoundableWeakValid(&storage.Owner) || (actor && NativeApi::Functions().FoundableWeakValid(&actor->Actor));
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
    static bool FindTargetIndex(const FoundableLootDefinition& definition,
        const SDK::FGuid& spawnerGuid, std::size_t& targetIndex,
        bool& isAmmunitionBox)
    {
        const auto placement = std::ranges::find_if(definition.Placements,
            [&spawnerGuid](const auto& candidate) { return Matches(spawnerGuid, candidate.SpawnerGuid); });
        if (placement != definition.Placements.end())
        {
            targetIndex = static_cast<std::size_t>(placement - definition.Placements.begin());
            isAmmunitionBox = false;
            return true;
        }
        const auto ammunitionBox = std::ranges::find_if(definition.ObservedTemplates,
            [&spawnerGuid](const auto& candidate) { return Matches(spawnerGuid, candidate.SpawnerGuid); });
        if (ammunitionBox == definition.ObservedTemplates.end())
        {
            return false;
        }
        targetIndex = definition.Placements.size()
            + static_cast<std::size_t>(ammunitionBox - definition.ObservedTemplates.begin());
        isAmmunitionBox = true;
        return true;
    }

    /** Confirms the saved ID still maps in both directions to this built entity. */
    static bool ResolveHandle(SDK::UCrMassPersistentIDSubsystem& ids,
        const SDK::FCrMassPersistentEntityID& key, const void* manager, Entity& handle)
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
            && NativeApi::Functions().IsMassEntityValid(manager, handle)
            && NativeApi::Functions().FoundableBuilt(manager, handle);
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
    static bool EnsureSecondLootBoxColumn(Storage& staged, const SDK::UScriptStruct* type)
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
        NativeApi::Functions().FoundableInitialize(type, scratch, 1);
        // The matched observer lambda has no captured state and only uses its storage and dimensions.
        NativeApi::Functions().FoundableInitializeSlots(nullptr, scratch, 1, 2);
        const bool validSlot = scratch->Items.Num() == 2 && IsLootBoxSlot(scratch->Items[1], 1)
            && scratch->Items[1].SlotID.ID != staged.Items[0].SlotID.ID;
        if (validSlot)
        {
            auto& secondSlot = scratch->Items[1];
            secondSlot.ReplicationID = -1;
            secondSlot.ReplicationKey = -1;
            NativeApi::Functions().FoundableAddSlot(&staged, static_cast<SDK::FCrStorageItem&&>(secondSlot));
        }
        NativeApi::Functions().FoundableDestroy(type, scratch, 1);
        return validSlot && staged.Items.Num() == 2 && IsLootBoxSlot(staged.Items[1], 1);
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
      _targets(definition.Placements.size() + definition.ObservedTemplates.size()),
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
        "Replay: foundables catalog=%zu targets=%zu resolved=%zu previously-empty=%zu "
        "previously-nonempty=%zu confirmed-partial=%zu regenerated=%zu empty-row-exclusions=%zu "
        "item-classes=%zu lem-rows-selected=%zu ammo-boxes-restored=%zu generated-stacks=%zu failures=%zu elapsed-ms=%.2f",
        _definition.ConsideredCount, _targets.size(), _resolved, _empty,
        _withRemainingLoot, _partiallyLooted, _committed,
        _definition.EmptyRowExclusionCount,
        _classesResolved, _lemRowsSelected, _ammunitionBoxesRestored, _generatedStacks, _failures, elapsed);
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
        return Fail("native storage layout differs from the Client SDK");
    }
    if (!ResolveItems(world) || !ResolveTargets(world, entityManager))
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
    for (std::size_t index = 0; index < _definition.ObservedTemplates.size(); ++index)
    {
        const auto targetIndex = _definition.Placements.size() + index;
        if (!PrepareAmmunitionTarget(_targets[targetIndex],
            _definition.ObservedTemplates[index]))
        {
            return false;
        }
    }
    _prepared = true;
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
        if (!_items[index] || _items[index]->UIItemType == SDK::EUIItemType::BlueprintItem
            || _items[index]->MaxStack <= 0)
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
            "Replay: %s LEM selection original=%ls selected=%ls tier=%u fallback-authored=%s",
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
        if (!ResolveTargetEntry(entry.Key(), entry.Value().OwningSpawnerGuid, entityManager, *ids,
            foundableType, inventoryType, actorType, &executed))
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
    bool isAmmunitionBox = false;
    if (!Native::FindTargetIndex(_definition, spawnerGuid, targetIndex, isAmmunitionBox))
    {
        return true;
    }
    const auto& expectedGuid = isAmmunitionBox
        ? _definition.ObservedTemplates[
            targetIndex - _definition.Placements.size()].SpawnerGuid
        : _definition.Placements[targetIndex].SpawnerGuid;
    auto& target = _targets[targetIndex];
    SDK::FMassEntityHandle handle{};
    if (target.Live || !Native::ResolveHandle(ids, persistentId, entityManager, handle))
    {
        return Fail("duplicate or invalid persistent identity for a supported GUID");
    }
    const auto* foundable = static_cast<const SDK::FCrMassFoundableFragment*>(
        NativeApi::Functions().FoundableFragment(entityManager, handle, foundableType));
    auto* inventory = static_cast<SDK::FCrInventoryFragment*>(
        NativeApi::Functions().FoundableFragment(entityManager, handle, inventoryType));
    const auto& executed = *static_cast<const Native::ExecutedSet*>(executedSet);
    if (!foundable || !inventory || !Native::Matches(foundable->OwningSpawnerGuid, expectedGuid)
        || !Native::WasExecuted(executed, expectedGuid))
    {
        return Fail("foundable template ownership, executed marker or inventory validation failed");
    }
    const auto selection = isAmmunitionBox
        ? _definition.ObservedTemplates[targetIndex - _definition.Placements.size()].Inventory
        : _definition.Placements[targetIndex].Inventory;
    target.UsesInputContainer = selection == FoundableInventorySelection::PreferPopulatedInput
        && inventory->InputInventoryContainer.Items.Num() > 0;
    auto& storage = target.UsesInputContainer
        ? inventory->InputInventoryContainer : inventory->MainInventoryContainer;
    if (Native::HasResidentRepresentation(entityManager, handle, actorType, storage))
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
bool FoundableRegeneration::PrepareTarget(Target& target, const FoundablePlacement& placement)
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
        || !Native::EnsureSecondLootBoxColumn(*target.Staged, _storageType)))
    {
        return Fail("undersized Lootbox_C does not have the expected native slot layout");
    }
    for (const auto& row : _definition.GetLootRows(placement))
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
bool FoundableRegeneration::PrepareAmmunitionTarget(Target& target,
    const ObservedLootTemplate& ammunitionBox)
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

/** Inserts one observed ammunition stack only when its item and capacity contracts validate. */
bool FoundableRegeneration::InsertObservedStack(Target& target,
    const ObservedLootStack& observedStack)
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
                "Replay: ammunition insertion failed guid=%08X-%08X-%08X-%08X persistent-id=%u "
                "item=%ls requested=%d uninserted=%d max-stack=%d slots=%d",
                target.SpawnerGuid[0], target.SpawnerGuid[1], target.SpawnerGuid[2], target.SpawnerGuid[3],
                target.PersistentId, _definition.ItemClassPaths[observedStack.ItemClassIndex],
                stackQuantity, uninserted, item->MaxStack, target.Staged->Items.Num());
            return Fail("native inventory capacity rejected an observed ammunition stack");
        }
        remaining -= stackQuantity;
    }
    return true;
}

/** Gives each bounded native stack a fresh item identity and uses native slot/filter handling. */
bool FoundableRegeneration::InsertNativeStack(Target& target, SDK::UAuItemDataBase* item,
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
    stack.ItemId = NativeApi::Functions().FoundableGenerate();
    stack.ItemDataBase = item;
    stack.Count = quantity;
    if (!Native::HasItemId(stack.ItemId))
    {
        return false;
    }
    uninserted = NativeApi::Functions().FoundableMerge(target.Staged, stack, false);
    return true;
}

/** Detects a guaranteed loot shortfall without assuming a previous variable roll's value. */
bool FoundableRegeneration::HasAuthoredLootShortfall(const SDK::FCrItemsStorageContainer& storage,
    const FoundablePlacement& placement) const
{
    std::vector<std::int64_t> required(_definition.ItemClassPaths.size());
    for (const auto& row : _definition.GetLootRows(placement))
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
bool FoundableRegeneration::RemoveStoredItems(SDK::FCrItemsStorageContainer& storage)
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
        NativeApi::Functions().FoundableRemove(&storage, slot.Item.ItemId, slot.Item.Count);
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
bool FoundableRegeneration::InsertLootRow(Target& target, const FoundablePlacement& placement,
    const FoundableLootRow& row)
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
void FoundableRegeneration::ReportInsertionFailure(const Target& target,
    const FoundablePlacement& placement, const FoundableLootRow& row,
    const SDK::FAuSimpleItem& stack, int32_t uninserted) const
{
    const auto& guid = placement.SpawnerGuid;
    const auto placementNumber = static_cast<std::size_t>(&placement - _definition.Placements.data()) + 1;
    const auto& slots = target.Staged->Items;
    _self->logger->Warn(_self,
        "Replay: insertion failed placement=%zu guid=%08X-%08X-%08X-%08X persistent-id=%u "
        "container=%s authored-source-item=%ls requested=%d uninserted=%d max-stack=%d live-slots=%d staged-slots=%d",
        placementNumber, guid[0], guid[1], guid[2], guid[3], target.PersistentId,
        target.UsesInputContainer ? "input" : "main", _definition.ItemClassPaths[row.ItemClassIndex],
        stack.Count, uninserted, stack.ItemDataBase->MaxStack, target.Live->Items.Num(), slots.Num());
    for (const auto& slot : slots)
    {
        bool filterAcceptsItem = slot.ItemTypeFilter.Num() == 0;
        for (const auto* allowedItem : slot.ItemTypeFilter)
        {
            filterAcceptsItem |= allowedItem == stack.ItemDataBase;
        }
        _self->logger->Warn(_self,
            "Replay: insertion slot id=%d column=%d row=%d disabled=%d filters=%d "
            "filter-accepts-item=%d occupied=%d count=%d same-item=%d",
            slot.SlotID.ID, slot.Column, slot.Row, slot.bIsDisabled, slot.ItemTypeFilter.Num(),
            filterAcceptsItem, Native::HasItemId(slot.Item.ItemId), slot.Item.Count,
            slot.Item.ItemDataBase == stack.ItemDataBase);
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
        _ammunitionBoxesRestored += target.IsAmmunitionBox;
#ifdef _DEBUG
        _self->logger->Debug(_self, "Replay: restored foundable %08X-%08X-%08X-%08X persistent-id=%u",
            target.SpawnerGuid[0], target.SpawnerGuid[1], target.SpawnerGuid[2], target.SpawnerGuid[3],
            target.PersistentId);
#endif
        ++_committed;
    }
}
}
#endif
