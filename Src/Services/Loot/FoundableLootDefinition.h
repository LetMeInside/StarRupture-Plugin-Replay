/** Describes individually authored loot rows, reusable preset rows, and inventory selection. */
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

    /** Stores one immutable shared native loot preset with its authored row order. */
    struct FoundableLootPreset
    {
        const char* Name;
        std::span<const FoundableLootRow> Rows;
    };

    /** Associates a placed spawner with its authored rows and an optional shared preset. */
    struct FoundablePlacement
    {
        std::array<std::uint32_t, 4> SpawnerGuid;
        std::size_t FirstLootRow;
        std::size_t LootRowCount;
        bool RequiresSecondColumn = false;
        FoundableInventorySelection Inventory = FoundableInventorySelection::PreferPopulatedInput;
        std::size_t PresetIndex = static_cast<std::size_t>(-1);
    };

    /** Maps each authored Gem row to the tier that replacement selection must preserve. */
    struct AuthoredLemRow
    {
        std::size_t ItemClassIndex;
        ReplayLemTier Tier;
    };

    /** Borrows placement rows and shared preset definitions for one reset. */
    struct FoundableLootDefinition
    {
        const char* FacilityName;
        std::span<const FoundablePlacement> Placements;
        std::span<const FoundableLootRow> LootRows;
        std::span<const FoundableLootPreset> Presets;
        std::span<const wchar_t* const> ItemClassPaths;
        std::span<const AuthoredLemRow> AuthoredLemRows;
        std::size_t ConsideredCount;
        std::size_t EmptyRowExclusionCount;

        /** Returns the consecutive rows for a placement in authored order. */
        std::span<const FoundableLootRow> GetLootRows(const FoundablePlacement& placement) const
        {
            return LootRows.subspan(placement.FirstLootRow, placement.LootRowCount);
        }

        /** Returns the shared preset rows assigned to a placement, or an empty span. */
        std::span<const FoundableLootRow> GetPresetRows(const FoundablePlacement& placement) const
        {
            if (placement.PresetIndex == static_cast<std::size_t>(-1))
            {
                return {};
            }
            return Presets[placement.PresetIndex].Rows;
        }
    };
}
#endif
