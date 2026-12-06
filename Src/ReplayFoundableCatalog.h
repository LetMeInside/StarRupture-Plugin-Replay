/**
 * Supplies immutable FE1 authored foundable rows and separate save-derived ammunition templates.
 * The research catalog records cooked placement provenance and reference-save correlations.
 */
#pragma once

#ifdef MODLOADER_CLIENT_BUILD
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Replay
{
/** Stores cooked loot rows and separately identified observed templates keyed by native spawner GUID. */
class ReplayFoundableCatalog final
{
public:
    /** Identifies one authored loot roll and its generated Blueprint class. */
    struct LootRow
    {
        std::size_t ItemClassIndex;
        float ProbabilityOfSpawn;
        int MinimumQuantity;
        int MaximumQuantity;
    };

    /** Associates a placed spawner with its consecutive rows in the catalog. */
    struct Placement
    {
        std::array<std::uint32_t, 4> SpawnerGuid;
        std::size_t FirstLootRow;
        std::size_t LootRowCount;
        bool RequiresSecondColumn = false;
    };

    /** Stores one fixed native item stack copied from the retained FE_Init save evidence. */
    struct ObservedStack
    {
        std::size_t ItemClassIndex;
        int Quantity;
    };

    /** Associates a persistent lootbox spawner with its observed two-stack ammunition template. */
    struct ObservedAmmunitionBox
    {
        std::array<std::uint32_t, 4> SpawnerGuid;
        std::array<ObservedStack, 2> Stacks;
    };

    static constexpr std::size_t ConsideredCount = 99;
    static constexpr std::size_t EmptyRowCount = 32;
    static constexpr std::size_t ObservedAmmunitionRowCount = 8;

    /** Returns the authored rows for a placement from Placements, in cooked order. */
    static constexpr std::span<const LootRow> GetLootRows(const Placement& placement)
    {
        return std::span<const LootRow>{LootRows}.subspan(
            placement.FirstLootRow, placement.LootRowCount);
    }

    /** Targeted generated-class paths, indexed by LootRow::ItemClassIndex. */
    static constexpr std::array<const wchar_t*, 30> ItemClassPaths{{
        L"/Game/Chimera/Items/I_DataItemB3.I_DataItemB3_C",
        L"/Game/Chimera/Weapons/AmmoTypes/I_HeavyAmmoItem.I_HeavyAmmoItem_C",
        L"/Game/Chimera/Items/I_HealthShards.I_HealthShards_C",
        L"/Game/Chimera/Weapons/AmmoTypes/I_StandardAmmoItem.I_StandardAmmoItem_C",
        L"/Game/Chimera/Items/I_AntidoteShards.I_AntidoteShards_C",
        L"/Game/Chimera/Weapons/AmmoTypes/I_PistolAmmoItem.I_PistolAmmoItem_C",
        L"/Game/Chimera/Items/I_ArmoryToken.I_ArmoryToken_C",
        L"/Game/Chimera/Items/I_DataItemA3.I_DataItemA3_C",
        L"/Game/Chimera/Items/I_Generator.I_Generator_C",
        L"/Game/Chimera/Items/I_Accumulator.I_Accumulator_C",
        L"/Game/Chimera/Items/I_Gyroscope.I_Gyroscope_C",
        L"/Game/Chimera/PlayerProgression/Gems/I_MaxShieldGemT2.I_MaxShieldGemT2_C",
        L"/Game/Chimera/Items/I_DataItemC2.I_DataItemC2_C",
        L"/Game/Chimera/Items/I_DataItemC3.I_DataItemC3_C",
        L"/Game/Chimera/Items/I_ClearCapsules.I_ClearCapsules_C",
        L"/Game/Chimera/Items/I_ElectromagneticCoil.I_ElectromagneticCoil_C",
        L"/Game/Chimera/Items/I_DataItemD3.I_DataItemD3_C",
        L"/Game/Chimera/Items/I_DataItemFinalChest_T2.I_DataItemFinalChest_T2_C",
        L"/Game/Chimera/Items/I_NutriBar.I_NutriBar_C",
        L"/Game/Chimera/Items/I_NutriBlockCapsules.I_NutriBlockCapsules_C",
        L"/Game/Chimera/PlayerProgression/Gems/I_MaxHealthSurvivalGemT2.I_MaxHealthSurvivalGemT2_C",
        L"/Game/Chimera/Items/I_RegenCapsules.I_RegenCapsules_C",
        L"/Game/Chimera/Items/I_DataItemFinalChest_T1.I_DataItemFinalChest_T1_C",
        L"/Game/Chimera/Weapons/AmmoTypes/I_ShotgunAmmoItem.I_ShotgunAmmoItem_C",
        L"/Game/Chimera/PlayerProgression/Gems/I_ToolCooldownGemT3.I_ToolCooldownGemT3_C",
        L"/Game/Chimera/PlayerProgression/Gems/I_DodgeCostGemT2.I_DodgeCostGemT2_C",
        L"/Game/Chimera/PlayerProgression/Gems/I_MaxStaminaGemT3.I_MaxStaminaGemT3_C",
        L"/Game/Chimera/PlayerProgression/Gems/I_ConsumableStatsGem.I_ConsumableStatsGem_C",
        L"/Game/Chimera/PlayerProgression/Gems/I_WeaponReloadSpeedGem.I_WeaponReloadSpeedGem_C",
        L"/Game/Chimera/PlayerProgression/Gems/I_ShieldCooldownGemT2.I_ShieldCooldownGemT2_C",
    }};

    /** The native entrance body refreshed only with the admitted FE1 batch. */
    static constexpr Placement ExteriorCompanionPlacement{
        {0x51BA6A4Cu, 0x4933525Fu, 0x858311A6u, 0xCC39A174u}, 107, 1, false};

    /** Observed FE_Init ammo contents; these are save-derived templates, not authored cooked loot rows. */
    static constexpr std::array<ObservedAmmunitionBox, 4> ObservedAmmunitionBoxes{{
        {{0xF5F7D725u, 0x4B8DAB9Au, 0xF71B2E83u, 0xA7251AE4u}, {{{23, 125}, {1, 121}}}},
        {{0xB07C7456u, 0x4D3633C9u, 0x8E84A8A1u, 0x47A3671Au}, {{{5, 177}, {3, 161}}}},
        {{0xFFBAE80Fu, 0x42694799u, 0x26C96BA5u, 0xBFD00DF5u}, {{{1, 145}, {3, 108}}}},
        {{0x0303749Eu, 0x4B55AFF7u, 0x608E8F90u, 0x9CC3B72Au}, {{{23, 176}, {3, 121}}}},
    }};

    static constexpr std::size_t CurrentEmptyRowExclusionCount =
        EmptyRowCount - ObservedAmmunitionBoxes.size();

    /** Existing 67 interior/entrance placements with authored item rows and the entrance companion. */
    static constexpr std::array<Placement, 67> Placements{{
        {{0xDBB2C106u, 0x4E677451u, 0x8B85669Bu, 0x080DFDE2u}, 0, 1},
        {{0x2CED0B2Bu, 0x414F05B8u, 0x06093A9Eu, 0xF47B4E82u}, 1, 2},
        {{0x9BC4D1A5u, 0x416EA47Du, 0xF2971E9Au, 0x7C3F6290u}, 3, 2},
        {{0xF962D29Du, 0x479E0BA6u, 0x6C34BAB2u, 0xA6D968A4u}, 5, 2},
        {{0xAA532D27u, 0x43721378u, 0x0528579Au, 0x23E0F9CCu}, 7, 1},
        {{0x1CE20862u, 0x41752CEDu, 0x4E537AAAu, 0x84AE89EAu}, 8, 2},
        {{0x93C46796u, 0x4F7406B0u, 0xC95BF199u, 0x0D915E1Du}, 10, 2},
        {{0xBEF68CFCu, 0x4C90BED4u, 0xB6B8A6B4u, 0x1EFBB5C1u}, 12, 3},
        {{0x73AF1B51u, 0x408C3D67u, 0x6507ADBDu, 0xAD674C50u}, 15, 1},
        {{0x33FFCD17u, 0x45731858u, 0x38083AB7u, 0x49C1257Du}, 16, 3},
        {{0xE1E2384Bu, 0x44282515u, 0x8884F4B4u, 0x0D1667D9u}, 19, 3},
        {{0x30F52096u, 0x495B2417u, 0xD7B436B6u, 0x7F6C8067u}, 22, 2},
        {{0x8D9294D1u, 0x4204D10Fu, 0x7ED18993u, 0x9B5DADA6u}, 24, 2},
        {{0x6ED6D269u, 0x48C93647u, 0x2B81F2A6u, 0x6E9749D0u}, 26, 2},
        {{0xF5414FE9u, 0x46551E8Bu, 0xDBFF3795u, 0x193EC0F6u}, 28, 1},
        {{0x6417DA0Bu, 0x41826C94u, 0x2A3D2EAFu, 0x880A6531u}, 29, 3},
        {{0xE5738B97u, 0x492DFC95u, 0x48BE718Au, 0x1EDA8F80u}, 32, 3},
        {{0x3DE3D623u, 0x47B67446u, 0xA39F49BFu, 0x1FE5E1B9u}, 35, 1},
        {{0xAE879A23u, 0x4F139916u, 0xB29A699Eu, 0x0D25C21Eu}, 36, 2},
        {{0x92400EAFu, 0x496B90CCu, 0x0E34BF8Eu, 0x39D56799u}, 38, 1},
        {{0xF454BEE0u, 0x4A513628u, 0x2BF40FB7u, 0xE5376E55u}, 39, 1},
        {{0x8944C9A2u, 0x431F6198u, 0xB55FCAB5u, 0x13F756BDu}, 40, 1},
        {{0x7DF8E061u, 0x4DF2A6B8u, 0xB6D0A2B4u, 0xA26C8D34u}, 41, 1},
        {{0x4BF25A1Du, 0x4595AFAEu, 0xC85A55A1u, 0x270ADE20u}, 42, 1},
        {{0x50A4B400u, 0x40C3C230u, 0x8D0BA9ABu, 0xD64F2F6Eu}, 43, 1},
        {{0x75F955AEu, 0x4BE06609u, 0xD6B49F81u, 0x433EA66Au}, 44, 1},
        {{0x04E705FEu, 0x4E5C1A09u, 0x85C762BEu, 0x6144CB3Cu}, 45, 1},
        {{0x84FE8CC8u, 0x4CB1124Bu, 0xE4201E81u, 0xE22E480Bu}, 46, 1},
        {{0x711304AFu, 0x45CACD98u, 0xA6D94DB4u, 0x9F8B7CF1u}, 47, 1},
        {{0xEF4C53B5u, 0x45A4FE52u, 0x64B3269Au, 0xAA4E008Du}, 48, 2},
        {{0xF7C7AC5Au, 0x43F2200Cu, 0x61A9EF81u, 0xE0CFFDF2u}, 50, 2},
        {{0x0E111150u, 0x4B7F7917u, 0x36C56A9Fu, 0x30A16BF4u}, 52, 2},
        {{0x3C09CE1Du, 0x4CD24460u, 0x2D057192u, 0x84322D42u}, 54, 1},
        {{0x48DDCEF5u, 0x4A2CA51Bu, 0x224F7485u, 0x3379134Cu}, 55, 2},
        {{0x588ADF2Cu, 0x486FFCA1u, 0x24586D9Au, 0x9195282Eu}, 57, 1},
        {{0x647C2D15u, 0x4106E40Fu, 0x81DA489Bu, 0x78F7114Au}, 58, 2},
        {{0xDEE1BB52u, 0x48BAAE18u, 0x717AAB86u, 0x9A16FCEAu}, 60, 1},
        {{0xA2F8D5D0u, 0x4B7A2FD9u, 0x45B74590u, 0x0705B8A1u}, 61, 2},
        {{0x21ACED5Du, 0x4D6F9C48u, 0xAFE84CBFu, 0x401DD951u}, 63, 2, true},
        {{0x22177264u, 0x4C508EA9u, 0x1F9EFA82u, 0xAEB2F7F9u}, 65, 3},
        {{0x72B9596Bu, 0x4E1DE038u, 0x6377C1A3u, 0xF812D4ABu}, 68, 1},
        {{0xB6BE630Au, 0x4F9B1D92u, 0xD16083B4u, 0x7C966A69u}, 69, 2, true},
        {{0x52DB30BFu, 0x43C974B0u, 0xC732878Bu, 0xCA697838u}, 71, 2},
        {{0x9340A071u, 0x4043131Eu, 0xDF30798Bu, 0xA28F2932u}, 73, 3},
        {{0x33DB5221u, 0x4FF9F011u, 0xC24CF0B1u, 0xC55A747Eu}, 76, 3},
        {{0x399426DFu, 0x4A8DCC78u, 0x67FA138Bu, 0x32F06EBDu}, 79, 1},
        // Foundable bodies in the separate FE1 dressing instance.
        {{0xC80A02C8u, 0x41F890ABu, 0xA29DE5BEu, 0x0FD29A88u}, 80, 1},
        {{0xB95BE128u, 0x4DA429C5u, 0xC945A591u, 0x1F5D2A0Eu}, 81, 3},
        {{0xF84636B8u, 0x4195FA5Fu, 0x1F0EF2BBu, 0x8E042098u}, 84, 1},
        {{0xA8458853u, 0x4F48DDB1u, 0x9DDED9B3u, 0xBD724957u}, 85, 1},
        {{0x2B1FB1E1u, 0x4CB4C047u, 0x0D055BB2u, 0x88E0D940u}, 86, 1},
        {{0x98C6FEF1u, 0x4E5E969Du, 0x3B65799Cu, 0x1DC2CB7Bu}, 87, 1},
        {{0xA43F28E5u, 0x43147337u, 0x5D2A6586u, 0x6785DCC4u}, 88, 1},
        {{0x21DB11BEu, 0x429EFBADu, 0x7C5B8EA9u, 0x95C94728u}, 89, 1},
        {{0x8FAC7425u, 0x4558325Fu, 0xF9614FB3u, 0xBD343A35u}, 90, 1},
        {{0x7D47A564u, 0x46BC48DCu, 0x557FD686u, 0xDC9958F8u}, 91, 1},
        {{0x8A655A39u, 0x46F608C9u, 0xAC7AFDB1u, 0x970E6B3Au}, 92, 1},
        {{0x21624131u, 0x403064F6u, 0x103927ADu, 0xEA6EF6CFu}, 93, 1},
        {{0x55BC741Bu, 0x43D17A4Eu, 0xA96AD989u, 0xD0819E25u}, 94, 3},
        {{0x8BB1377Bu, 0x4D4A87DEu, 0xF8C03A87u, 0x0C4781D1u}, 97, 1},
        {{0xEBA58BDCu, 0x44F7E561u, 0x471B0F8Au, 0xEA76B04Cu}, 98, 2},
        {{0x1A50A50Bu, 0x4C69C07Eu, 0xC274FB84u, 0xB088D828u}, 100, 1},
        {{0x562B9DF5u, 0x4661F758u, 0xAE14C9BCu, 0x92FFF15Bu}, 101, 1},
        {{0xBA70CD0Au, 0x48779BA5u, 0xE0C1F4ADu, 0x9099A3BCu}, 102, 1},
        {{0x9C033251u, 0x4E5FE27Eu, 0xC72AB9A4u, 0xE40E9097u}, 103, 2},
        {{0x0784F2FCu, 0x4F9C18C7u, 0xC382AFA1u, 0xA858D5E1u}, 105, 2},
        ExteriorCompanionPlacement,
    }};

private:
    static constexpr std::array<LootRow, 108> LootRows{{
        {0, 100.0f, 1, 1},
        {1, 100.0f, 30, 50},
        {2, 100.0f, 1, 1},
        {3, 100.0f, 16, 36},
        {4, 100.0f, 2, 2},
        {5, 100.0f, 17, 22},
        {6, 100.0f, 12, 12},
        {7, 100.0f, 1, 1},
        {8, 100.0f, 1, 1},
        {9, 100.0f, 1, 1},
        {6, 100.0f, 15, 15},
        {5, 100.0f, 70, 100},
        {9, 100.0f, 2, 2},
        {10, 100.0f, 3, 3},
        {8, 100.0f, 1, 1},
        {6, 100.0f, 10, 10},
        {6, 100.0f, 20, 20},
        {11, 100.0f, 1, 1},
        {5, 100.0f, 20, 40},
        {3, 100.0f, 50, 70},
        {10, 100.0f, 1, 1},
        {8, 100.0f, 1, 1},
        {9, 100.0f, 2, 2},
        {10, 100.0f, 2, 2},
        {12, 100.0f, 3, 3},
        {9, 100.0f, 1, 1},
        {8, 100.0f, 1, 1},
        {9, 100.0f, 1, 1},
        {7, 100.0f, 1, 1},
        {13, 100.0f, 1, 1},
        {14, 100.0f, 1, 1},
        {4, 100.0f, 1, 1},
        {15, 100.0f, 3, 3},
        {9, 100.0f, 2, 2},
        {8, 100.0f, 2, 2},
        {16, 100.0f, 1, 1},
        {13, 100.0f, 1, 1},
        {4, 100.0f, 1, 1},
        {6, 100.0f, 10, 10},
        {14, 100.0f, 1, 1},
        {17, 100.0f, 1, 1},
        {14, 100.0f, 2, 2},
        {4, 100.0f, 2, 2},
        {18, 100.0f, 3, 3},
        {0, 100.0f, 1, 1},
        {14, 100.0f, 1, 1},
        {19, 100.0f, 1, 1},
        {16, 100.0f, 1, 1},
        {0, 100.0f, 1, 1},
        {6, 100.0f, 10, 10},
        {8, 100.0f, 1, 1},
        {13, 100.0f, 1, 1},
        {20, 100.0f, 1, 1},
        {17, 100.0f, 1, 1},
        {7, 100.0f, 1, 1},
        {10, 100.0f, 2, 2},
        {9, 100.0f, 1, 1},
        {10, 100.0f, 1, 1},
        {10, 100.0f, 1, 1},
        {15, 100.0f, 1, 1},
        {0, 100.0f, 1, 1},
        {16, 100.0f, 1, 1},
        {21, 100.0f, 1, 1},
        {14, 100.0f, 1, 1},
        {21, 100.0f, 1, 1},
        {12, 100.0f, 2, 2},
        {6, 100.0f, 8, 8},
        {15, 100.0f, 2, 2},
        {16, 100.0f, 1, 1},
        {4, 100.0f, 1, 1},
        {21, 100.0f, 2, 2},
        {17, 100.0f, 1, 1},
        {22, 100.0f, 3, 3},
        {10, 100.0f, 2, 2},
        {3, 100.0f, 30, 50},
        {15, 100.0f, 2, 2},
        {3, 100.0f, 50, 70},
        {23, 100.0f, 50, 70},
        {1, 100.0f, 50, 70},
        {13, 100.0f, 1, 1},
        {6, 100.0f, 5, 5},
        {24, 100.0f, 1, 1},
        {5, 100.0f, 8, 8},
        {19, 100.0f, 1, 1},
        {15, 100.0f, 1, 1},
        {10, 100.0f, 1, 1},
        {15, 100.0f, 1, 1},
        {6, 100.0f, 6, 6},
        {9, 100.0f, 1, 1},
        {6, 100.0f, 12, 12},
        {0, 100.0f, 1, 1},
        {6, 100.0f, 10, 10},
        {0, 100.0f, 1, 1},
        {25, 100.0f, 1, 1},
        {26, 100.0f, 1, 1},
        {16, 100.0f, 1, 1},
        {15, 100.0f, 4, 4},
        {27, 100.0f, 1, 1},
        {28, 100.0f, 1, 1},
        {23, 100.0f, 40, 66},
        {29, 100.0f, 1, 1},
        {6, 100.0f, 10, 10},
        {2, 100.0f, 1, 1},
        {10, 100.0f, 1, 1},
        {4, 100.0f, 1, 1},
        {4, 100.0f, 1, 1},
        {3, 100.0f, 20, 40},
        {9, 100.0f, 1, 1},
    }};
};
}
#endif
