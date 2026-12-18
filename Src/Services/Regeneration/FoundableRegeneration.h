/**
 * Prepares and commits each selected foundable's authored and shared-preset inventory rows.
 * One game-thread operation owns its temporary Unreal inventories until scope exit.
 */
#pragma once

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
class AActor;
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

    /** Publishes and verifies every prepared inventory after ordinary reset mutation. */
    bool Commit(SDK::UWorld* world);

    /** Revalidates the committed native inventories after later regeneration mutations. */
    bool VerifyCommitted(SDK::UWorld* world, const char* stage);

#ifdef _DEBUG
    /** Logs the catalog's exterior reference inventory from an existing lifecycle boundary. */
    static void DebugObserveReferenceInventory(IPluginSelf* self,
        const FoundableLootDefinition& definition, SDK::UWorld* world, const char* stage);

    /** Observes the exact reference inventory when its native foundable representation begins play. */
    static void DebugObserveReferenceRepresentation(IPluginSelf* self,
        SDK::AActor* actor, SDK::UWorld* world);
#endif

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

    /** Owns staged contents and retains only durable identity between Mass accesses. */
    struct Target
    {
        SDK::FCrItemsStorageContainer* Staged = nullptr;
        std::vector<std::int64_t> GeneratedQuantities;
        std::uint32_t PersistentId = 0;
        std::array<std::uint32_t, 4> SpawnerGuid{};
        std::int32_t OriginalSlotCount = 0;
        std::int32_t CapacityLimitedRows = 0;
        std::int32_t OmittedCapacityItems = 0;
        std::int32_t OmittedRows = 0;
        bool UsesInputContainer = false;
        bool Skipped = false;
        bool MutationAttempted = false;
        bool Committed = false;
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

    /** Reacquires each validated destination only for the duration of its staging operation. */
    bool PrepareResolvedTargets(SDK::UWorld* world);

    /** Prepares one exact target after disposing of all earlier borrowed Mass references. */
    bool PrepareResolvedTarget(SDK::UWorld* world, Target& target);

    /** Validates and stages ownership metadata for one existing persistent foundable entity. */
    bool ResolveTargetEntry(const SDK::FCrMassPersistentEntityID& persistentId,
        const SDK::FGuid& spawnerGuid, void* entityManager, SDK::UCrMassPersistentIDSubsystem& ids,
        SDK::UScriptStruct* foundableType, SDK::UScriptStruct* inventoryType,
        SDK::UScriptStruct* actorType, const void* executedSet);

    /** Defers staging while an actor representation still owns the authoritative inventory. */
    bool DeferResidentTarget(Target& target,
        const SDK::FCrMassPersistentEntityID& persistentId,
        const std::array<std::uint32_t, 4>& spawnerGuid,
        void* entityManager, SDK::UScriptStruct* actorType,
        const SDK::FMassEntityHandle& handle,
        const SDK::FCrItemsStorageContainer& storage);

    /** Records the exact resident deferral identity and applies existing pre-mutation policy. */
    bool DeferPreparedTarget(Target& target,
        const SDK::FMassEntityHandle& handle, bool storageOwnerValid,
        bool actorRepresentationValid);

    /** Validates one live inventory and stages removal and replacement using its native slot layout. */
    bool PrepareTarget(Target& target, const FoundablePlacement& placement,
        SDK::FCrItemsStorageContainer& live);

    /** Applies every accepted authored and preset roll to one independent staged inventory. */
    bool InsertPlacementRows(Target& target, const FoundablePlacement& placement);

    /** Counts staged stacks and emits the reference target's staging observation. */
    void CompleteTargetStaging(const Target& target);

    /** Confirms native insertion stopped only because every compatible slot is full. */
    bool IsNativeCapacityExhausted(const SDK::FCrItemsStorageContainer& storage,
        SDK::UAuItemDataBase* item) const;

    /** Retains the exact target identity while reporting a safely contained skip. */
    void SkipTarget(Target& target, const char* reason, std::uint32_t persistentId = 0);

    /** Confirms staged quantities match the successful generation operations for this target. */
    bool VerifyStagedInventory(const Target& target,
        const FoundablePlacement& placement) const;

    /** Reacquires and validates the exact prepared destination from its persistent identity. */
    bool ReacquireTarget(SDK::UWorld* world, const Target& target,
        void** entityManager, const SDK::UScriptStruct** actorType,
        SDK::FCrItemsStorageContainer** storage, SDK::FMassEntityHandle* handle,
        bool verifySelection = true);

    /** Publishes one target and verifies its freshly reacquired authoritative contents. */
    bool CommitTarget(SDK::UWorld* world, Target& target);

    /** Verifies one target's freshly reacquired inventory against its accepted staged result. */
    bool VerifyTarget(SDK::UWorld* world, const Target& target,
        const char* stage);

    /** Logs an essential inventory integrity failure and suppresses batch success. */
    bool ReportIntegrityFailure(const Target& target, const char* stage,
        const char* reason);

    /** Creates independent native storage, copies its slot rules, and clears only the staged contents. */
    bool StageTargetInventory(Target& target, const SDK::FCrItemsStorageContainer& live);

    /** Allocates and initializes staging before any authoritative fragment is borrowed. */
    bool InitializeTargetInventory(Target& target);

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
        const FoundableLootRow& row);

    /** Logs the rejected stack and the staged slots that native insertion could inspect. */
    void ReportInsertionFailure(const Target& target, const FoundablePlacement& placement,
        const FoundableLootRow& row, const SDK::FAuSimpleItem& stack, int32_t uninserted) const;

    /** Reports a failed preparation step without touching live inventories. */
    bool Fail(const char* reason);

#ifdef _DEBUG
    /** Observes exact staged slots before production staging verification can fail. */
    void DebugLogCompletedStaging(const Target& target) const;

    /** Resolves the reference target's exact live authoritative storage by catalog identity. */
    static bool DebugResolveReferenceInventory(IPluginSelf* self,
        const FoundablePlacement& placement, SDK::UWorld* world,
        std::uint32_t& persistentId, bool& usesInputContainer,
        void*& entityManager, const SDK::UScriptStruct*& actorType,
        SDK::FCrItemsStorageContainer*& storage, SDK::FMassEntityHandle& handle,
        bool reportUnavailable = true);

    /** Logs every slot of a freshly resolved reference inventory. */
    static void DebugLogObservedSlots(IPluginSelf* self,
        const SDK::FCrItemsStorageContainer& storage, const char* stage);

    /** Writes a bounded slot-by-slot view for the catalog-selected reference target. */
    void DebugLogReferenceInventory(const Target& target,
        const SDK::FCrItemsStorageContainer& storage, const SDK::FMassEntityHandle& handle,
        const char* stage, bool storageOwnerValid, bool actorRepresentationValid) const;
#endif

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
    std::size_t _omittedCapacityItems = 0;
    std::size_t _skippedTargets = 0;
    std::size_t _committed = 0;
    std::size_t _failures = 0;
    const char* _lastFailureReason = nullptr;
    bool _prepared = false;
    bool _commitAttempted = false;
    bool _residentDeferral = false;
    bool _residentDeferralUsesInputContainer = false;
    std::uint32_t _residentDeferralPersistentId = 0;
    std::array<std::uint32_t, 4> _residentDeferralSpawnerGuid{};
};
}
