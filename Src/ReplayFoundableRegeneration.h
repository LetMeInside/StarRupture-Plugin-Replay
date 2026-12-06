/**
 * Prepares and commits the complete FE1 authored foundable inventory reset.
 * One game-thread operation owns its temporary Unreal inventories until scope exit.
 */
#pragma once

#ifdef MODLOADER_CLIENT_BUILD
#include "ReplayFoundableCatalog.h"
#include "ReplayLemCatalog.h"
#include <array>
#include <chrono>
#include <random>

struct IPluginSelf;
struct IPluginHookScanner;
namespace SDK
{
class UWorld;
class UClass;
class UAuItemDataBase;
class UAuItemDataBaseSubsystem;
class UCrMassPersistentIDSubsystem;
class UScriptStruct;
struct FAuSimpleItem;
struct FCrMassPersistentEntityID;
struct FCrItemsStorageContainer;
struct FGuid;
}

namespace Replay
{
/** Owns one prepared batch for the authoritative world supplied by reset admission. */
class ReplayFoundableRegeneration final
{
public:
    /** Resolves the Client contracts in ModLoader's synchronous startup scan session. */
    static bool ResolveBindings(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Starts accounting for a synchronous reset using the plugin's native interfaces and logger. */
    explicit ReplayFoundableRegeneration(IPluginSelf* self);

    /** Releases all constructed staging inventories and logs the batch outcome. */
    ~ReplayFoundableRegeneration();

    ReplayFoundableRegeneration(const ReplayFoundableRegeneration&) = delete;
    ReplayFoundableRegeneration& operator=(const ReplayFoundableRegeneration&) = delete;

    /** Resolves every persistent inventory and builds all replacements before live mutation. */
    bool Prepare(SDK::UWorld* world, void* entityManager);

    /** Publishes prepared contents after the caller applies the admitted ordinary-spawner reset. */
    void Commit();

private:
    /** Native implementation details and resolved bindings, defined in the implementation file. */
    struct Native;
    static Native _bindings;

    /** Owns the stage allocation and borrows the unchanged live inventory until commit. */
    struct Target
    {
        SDK::FCrItemsStorageContainer* Live = nullptr;
        SDK::FCrItemsStorageContainer* Staged = nullptr;
        std::uint32_t PersistentId = 0;
        std::array<std::uint32_t, 4> SpawnerGuid{};
        bool UsesInputContainer = false;
        bool IsAmmunitionBox = false;
    };

    /** Maps each authored FE1 Gem row to the tier that replacement selection must preserve. */
    struct AuthoredGemRow
    {
        std::size_t ItemClassIndex;
        ReplayLemTier Tier;
    };

    static constexpr std::array<AuthoredGemRow, 8> AuthoredGemRows{{
        {11, ReplayLemTier::Tier2},
        {20, ReplayLemTier::Tier2},
        {24, ReplayLemTier::Tier3},
        {25, ReplayLemTier::Tier2},
        {26, ReplayLemTier::Tier3},
        {27, ReplayLemTier::Tier1},
        {28, ReplayLemTier::Tier1},
        {29, ReplayLemTier::Tier2},
    }};

    /** Loads the catalog-authored item CDOs and registers them with the authoritative item database. */
    bool ResolveItems(SDK::UWorld* world);

    /** Selects and registers tier-matched LEM replacements once for this prepared batch. */
    bool PrepareGemReplacements(SDK::UClass* classClass, SDK::UClass* itemBase,
        SDK::UClass* gemBase, SDK::UAuItemDataBaseSubsystem* itemDatabase);

    /** Selects randomized definitions for one tier without reusing a candidate in this batch. */
    void PrepareGemTier(ReplayLemTier tier, SDK::UClass* classClass, SDK::UClass* itemBase,
        SDK::UClass* gemBase, SDK::UAuItemDataBaseSubsystem* itemDatabase);

#ifdef _DEBUG
    /** Logs each transient LEM selection and whether selection fell back to the authored item. */
    void LogGemSelectionDiagnostics() const;
#endif

    /** Resolves the live map entries and verifies the native identity and ownership of all targets. */
    bool ResolveTargets(SDK::UWorld* world, void* entityManager);

    /** Validates and stages ownership metadata for one existing persistent foundable entity. */
    bool ResolveTargetEntry(const SDK::FCrMassPersistentEntityID& persistentId,
        const SDK::FGuid& spawnerGuid, void* entityManager, SDK::UCrMassPersistentIDSubsystem& ids,
        SDK::UScriptStruct* foundableType, SDK::UScriptStruct* inventoryType,
        SDK::UScriptStruct* actorType, const void* executedSet);

    /** Validates one live inventory and stages removal and replacement using its native slot layout. */
    bool PrepareTarget(Target& target, const ReplayFoundableCatalog::Placement& placement);

    /** Replaces one observed ammo-box inventory from the retained fixed two-stack template. */
    bool PrepareAmmunitionTarget(Target& target,
        const ReplayFoundableCatalog::ObservedAmmunitionBox& ammunitionBox);

    /** Creates independent native storage, copies its slot rules, and clears only the staged contents. */
    bool StageTargetInventory(Target& target);

    /** Reconstructs one observed quantity as effective-MaxStack-bounded native item stacks. */
    bool InsertObservedStack(Target& target, const ReplayFoundableCatalog::ObservedStack& observedStack);

    /** Creates one bounded native stack with a fresh item identity and inserts it through the native container. */
    bool InsertNativeStack(Target& target, SDK::UAuItemDataBase* item, int quantity,
        std::int32_t& uninserted);

    /** Reports nonempty inventories with a provable shortfall against guaranteed authored quantities. */
    bool HasAuthoredLootShortfall(const SDK::FCrItemsStorageContainer& storage,
        const ReplayFoundableCatalog::Placement& placement) const;

    /** Clears all occupied slots of a stage using the original inventory item removal operation. */
    bool RemoveStoredItems(SDK::FCrItemsStorageContainer& storage);

    /** Rolls one authored row once and inserts its full quantity as valid native stacks. */
    bool InsertLootRow(Target& target, const ReplayFoundableCatalog::Placement& placement,
        const ReplayFoundableCatalog::LootRow& row);

    /** Logs the rejected stack and the staged slots that native insertion could inspect. */
    void ReportInsertionFailure(const Target& target, const ReplayFoundableCatalog::Placement& placement,
        const ReplayFoundableCatalog::LootRow& row, const SDK::FAuSimpleItem& stack, int32_t uninserted) const;

    /** Reports a failed preparation step without touching live inventories. */
    bool Fail(const char* reason);

    IPluginSelf* _self;
    Native* _native = nullptr;
    SDK::UScriptStruct* _storageType = nullptr;
    std::array<SDK::UAuItemDataBase*, ReplayFoundableCatalog::ItemClassPaths.size()> _items{};
    std::array<SDK::UAuItemDataBase*, ReplayFoundableCatalog::ItemClassPaths.size()> _selectedItems{};
    std::array<Target, ReplayFoundableCatalog::Placements.size()
        + ReplayFoundableCatalog::ObservedAmmunitionBoxes.size()> _targets{};
#ifdef _DEBUG
    std::array<const wchar_t*, ReplayFoundableCatalog::ItemClassPaths.size()> _selectedLemPaths{};
    std::array<bool, ReplayFoundableCatalog::ItemClassPaths.size()> _gemFallbackRows{};
#endif
    std::mt19937 _random;
    std::chrono::steady_clock::time_point _started;
    std::size_t _resolved = 0;
    std::size_t _empty = 0;
    std::size_t _withRemainingLoot = 0;
    std::size_t _partiallyLooted = 0;
    std::size_t _classesResolved = 0;
    std::size_t _lemRowsSelected = 0;
    std::size_t _ammunitionBoxesRestored = 0;
    std::size_t _generatedStacks = 0;
    std::size_t _committed = 0;
    std::size_t _failures = 0;
    bool _prepared = false;
};
}
#endif
