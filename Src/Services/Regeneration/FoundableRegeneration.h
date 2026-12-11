/**
 * Prepares and commits each selected foundable's authored and shared-preset inventory rows.
 * One game-thread operation owns its temporary Unreal inventories until scope exit.
 */
#pragma once

#ifdef MODLOADER_CLIENT_BUILD
#include "Services/Loot/FoundableLootDefinition.h"
#include <vector>
#include "Services/Loot/LemCatalog.h"
#include <array>
#include <chrono>
#include <cstdint>
#include <random>

struct IPluginSelf;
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
struct FMassEntityHandle;
struct FCrItemsStorageContainer;
struct FGuid;
}

namespace Replay
{
/** Owns one prepared batch for the authoritative world supplied by reset admission. */
class FoundableRegeneration final
{
public:
    /** Describes whether the exact saved Mass inventory can be safely prepared. */
    enum class ResidentRepresentationStatus : std::uint8_t
    {
        Unavailable,
        Resident,
        Retired
    };

    /** Starts accounting for a synchronous reset using the plugin's native interfaces and logger. */
    FoundableRegeneration(IPluginSelf* self, FoundableLootDefinition definition);

    /** Releases all constructed staging inventories and logs the batch outcome. */
    ~FoundableRegeneration();

    FoundableRegeneration(const FoundableRegeneration&) = delete;
    FoundableRegeneration& operator=(const FoundableRegeneration&) = delete;

    /** Resolves every persistent inventory and builds all replacements before live mutation. */
    bool Prepare(SDK::UWorld* world, void* entityManager);

    /** Publishes prepared contents after the caller applies the admitted ordinary-spawner reset. */
    void Commit();

    /** Checks only the previously blocked persistent inventory without preparing a reset batch. */
    static ResidentRepresentationStatus CheckResidentRepresentation(SDK::UWorld* world,
        const std::array<std::uint32_t, 4>& spawnerGuid, std::uint32_t persistentId,
        bool usesInputContainer);

    /** Awards participant-scaled Tier 3 LEMs and Warbonds through the shared reward Mass inventory. */
    static bool AwardReplayCompletionReward(IPluginSelf* self, SDK::UWorld* world,
        const std::array<std::uint32_t, 4>& spawnerGuid, const wchar_t* warbondClassPath,
        std::uint32_t participantCount);

    /** Returns the exact target identity when preparation stopped on a resident representation. */
    bool GetResidentDeferral(std::array<std::uint32_t, 4>* spawnerGuid,
        std::uint32_t* persistentId, bool* usesInputContainer) const;

private:
    /** Native implementation details and resolved bindings, defined in the implementation file. */
    struct Native;

    /** Owns the stage allocation and borrows the unchanged live inventory until commit. */
    struct Target
    {
        SDK::FCrItemsStorageContainer* Live = nullptr;
        SDK::FCrItemsStorageContainer* Staged = nullptr;
        std::uint32_t PersistentId = 0;
        std::array<std::uint32_t, 4> SpawnerGuid{};
        bool UsesInputContainer = false;
    };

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
    bool PrepareTarget(Target& target, const FoundablePlacement& placement);

    /** Creates independent native storage, copies its slot rules, and clears only the staged contents. */
    bool StageTargetInventory(Target& target);

    /** Creates one bounded native stack with a fresh item identity and inserts it through the native container. */
    bool InsertNativeStack(Target& target, SDK::UAuItemDataBase* item, int quantity,
        std::int32_t& uninserted);

    /** Reports nonempty inventories with a shortfall against guaranteed authored or preset rows. */
    bool HasAuthoredLootShortfall(const SDK::FCrItemsStorageContainer& storage,
        const FoundablePlacement& placement) const;

    /** Clears all occupied slots of a stage using the original inventory item removal operation. */
    bool RemoveStoredItems(SDK::FCrItemsStorageContainer& storage);

    /** Rolls one catalog row once; only the two verified one-slot authored overflows are best-effort. */
    bool InsertLootRow(Target& target, const FoundablePlacement& placement,
        const FoundableLootRow& row, bool authoredRow, std::size_t rowIndex);

    /** Logs the rejected stack and the staged slots that native insertion could inspect. */
    void ReportInsertionFailure(const Target& target, const FoundablePlacement& placement,
        const FoundableLootRow& row, const SDK::FAuSimpleItem& stack, int32_t uninserted) const;

    /** Reports a failed preparation step without touching live inventories. */
    bool Fail(const char* reason);

    /** Loads and registers one independently randomized Tier 3 LEM for each participant. */
    static bool ResolveReplayRewardLems(SDK::UWorld* world,
        std::uint32_t participantCount, std::vector<SDK::UAuItemDataBase*>& items);

    /** Resolves as many native Tier 3 LEMs and the authored Warbond definition as are available. */
    static void ResolveReplayRewardItems(SDK::UWorld* world, const wchar_t* warbondClassPath,
        std::uint32_t participantCount, std::vector<SDK::UAuItemDataBase*>& lemItems,
        SDK::UAuItemDataBase** warbond);

    /** Inserts the selected LEMs and split Warbond stacks using native capacity and merge rules. */
    static void InsertReplayReward(SDK::FCrItemsStorageContainer& live,
        const std::vector<SDK::UAuItemDataBase*>& lemItems, SDK::UAuItemDataBase* warbond,
        std::uint32_t warbondQuantity, std::uint32_t* insertedLems,
        std::uint32_t* insertedWarbonds);

    /** Inserts the complete reward batch and refreshes the current resident representation once. */
    static void InsertAndRefreshReplayReward(IPluginSelf* self,
        SDK::FCrItemsStorageContainer& live,
        void* entityManager, const SDK::UScriptStruct* actorType,
        const SDK::FMassEntityHandle& entity, std::uint32_t persistentId,
        bool usesInputContainer,
        const std::vector<SDK::UAuItemDataBase*>& lemItems, SDK::UAuItemDataBase* warbond,
        std::uint32_t participantCount, std::uint32_t* insertedLems,
        std::uint32_t* insertedWarbonds);

    /** Generates one native ID and returns the uninserted amount from the native merge. */
    static std::uint32_t InsertReplayRewardStack(SDK::FCrItemsStorageContainer& live,
        SDK::UAuItemDataBase* item, std::uint32_t quantity);

    /** Logs per-kind intended and inserted quantities and returns whether delivery was complete. */
    static bool LogReplayRewardDelivery(IPluginSelf* self, std::uint32_t participantCount,
        std::uint32_t insertedLems, std::uint32_t insertedWarbonds);

    /** Reports a pre-insertion failure with all intended quantities and the blocking reason. */
    static void LogFailedReplayRewardDelivery(IPluginSelf* self,
        std::uint32_t participantCount, const char* reason);

    IPluginSelf* _self;
    FoundableLootDefinition _definition;
    SDK::UScriptStruct* _storageType = nullptr;
    std::vector<SDK::UAuItemDataBase*> _items;
    std::vector<SDK::UAuItemDataBase*> _selectedItems;
    std::vector<Target> _targets;
#ifdef _DEBUG
    std::vector<const wchar_t*> _selectedLemPaths;
    std::vector<bool> _gemFallbackRows;
#endif
    std::mt19937 _random;
    std::chrono::steady_clock::time_point _started;
    std::size_t _resolved = 0;
    std::size_t _empty = 0;
    std::size_t _withRemainingLoot = 0;
    std::size_t _partiallyLooted = 0;
    std::size_t _classesResolved = 0;
    std::size_t _lemRowsSelected = 0;
    std::size_t _presetPlacementsApplied = 0;
    std::size_t _generatedStacks = 0;
    std::size_t _capacityLimitedRows = 0;
    std::size_t _committed = 0;
    std::size_t _failures = 0;
    bool _prepared = false;
    bool _residentDeferral = false;
    bool _residentDeferralUsesInputContainer = false;
    std::uint32_t _residentDeferralPersistentId = 0;
    std::array<std::uint32_t, 4> _residentDeferralSpawnerGuid{};
};
}
#endif
