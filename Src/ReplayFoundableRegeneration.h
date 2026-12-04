/**
 * Prepares and commits the complete FE1 authored foundable inventory reset.
 * One game-thread operation owns its temporary Unreal inventories until scope exit.
 */
#pragma once

#ifdef MODLOADER_CLIENT_BUILD
#include "ReplayFoundableCatalog.h"
#include <array>
#include <chrono>
#include <random>

struct IPluginSelf;
struct IPluginHookScanner;
namespace SDK
{
class UWorld;
class UAuItemDataBase;
class UScriptStruct;
struct FAuSimpleItem;
struct FCrItemsStorageContainer;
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
        bool UsesInputContainer = false;
    };

    /** Loads the catalog-authored item CDOs and registers them with the authoritative item database. */
    bool ResolveItems(SDK::UWorld* world);

    /** Resolves the live map entries and verifies the native identity and ownership of all targets. */
    bool ResolveTargets(SDK::UWorld* world, void* entityManager);

    /** Validates one live inventory and stages removal and replacement using its native slot layout. */
    bool PrepareTarget(Target& target, const ReplayFoundableCatalog::Placement& placement);

    /** Reports nonempty inventories with a provable shortfall against guaranteed authored quantities. */
    bool HasAuthoredLootShortfall(const SDK::FCrItemsStorageContainer& storage,
        const ReplayFoundableCatalog::Placement& placement) const;

    /** Clears all occupied slots of a stage using the original inventory item removal operation. */
    bool RemoveStoredItems(SDK::FCrItemsStorageContainer& storage);

    /** Rolls a catalog row once and inserts the complete stack into the independent stage. */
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
    std::array<Target, ReplayFoundableCatalog::Placements.size()> _targets{};
    std::mt19937 _random;
    std::chrono::steady_clock::time_point _started;
    std::size_t _resolved = 0;
    std::size_t _empty = 0;
    std::size_t _withRemainingLoot = 0;
    std::size_t _partiallyLooted = 0;
    std::size_t _classesResolved = 0;
    std::size_t _generatedStacks = 0;
    std::size_t _committed = 0;
    std::size_t _failures = 0;
    bool _prepared = false;
};
}
#endif
