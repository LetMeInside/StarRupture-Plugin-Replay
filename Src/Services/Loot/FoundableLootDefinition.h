/** Describes authored loot, observed templates and supplied inventory selection. */
#pragma once

#ifdef MODLOADER_CLIENT_BUILD
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "LemCatalog.h"

namespace Replay
{
/** Selects a native inventory fragment container for a placed foundable. */
enum class FoundableInventorySelection
{
    PreferPopulatedInput,
    MainInventoryContainer
};

    /** Identifies one authored loot roll and its generated Blueprint class. */
    struct FoundableLootRow
    {
        std::size_t ItemClassIndex;
        float ProbabilityOfSpawn;
        int MinimumQuantity;
        int MaximumQuantity;
    };

    /** Associates a placed spawner with its consecutive rows in the catalog. */
    struct FoundablePlacement
    {
        std::array<std::uint32_t, 4> SpawnerGuid;
        std::size_t FirstLootRow;
        std::size_t LootRowCount;
        bool RequiresSecondColumn = false;
        FoundableInventorySelection Inventory = FoundableInventorySelection::PreferPopulatedInput;
    };

    /** Stores one fixed native item stack copied from the retained FE_Init save evidence. */
    struct ObservedLootStack
    {
        std::size_t ItemClassIndex;
        int Quantity;
    };

    /** Associates a persistent spawner with its observed two-stack template. */
    struct ObservedLootTemplate
    {
        std::array<std::uint32_t, 4> SpawnerGuid;
        std::array<ObservedLootStack, 2> Stacks;
        FoundableInventorySelection Inventory;
    };

    /** Maps each authored Gem row to the tier that replacement selection must preserve. */
    struct AuthoredLemRow
    {
        std::size_t ItemClassIndex;
        ReplayLemTier Tier;
    };

    /** Borrows ordered authored data and separate observed templates for one reset. */
    struct FoundableLootDefinition
    {
        const char* FacilityName;
        std::span<const FoundablePlacement> Placements;
        std::span<const FoundableLootRow> LootRows;
        std::span<const wchar_t* const> ItemClassPaths;
        std::span<const ObservedLootTemplate> ObservedTemplates;
        std::span<const AuthoredLemRow> AuthoredLemRows;
        std::size_t ConsideredCount;
        std::size_t EmptyRowExclusionCount;

        /** Returns the consecutive rows for a placement in authored order. */
        std::span<const FoundableLootRow> GetLootRows(const FoundablePlacement& placement) const
        {
            return LootRows.subspan(placement.FirstLootRow, placement.LootRowCount);
        }
    };
}
#endif
