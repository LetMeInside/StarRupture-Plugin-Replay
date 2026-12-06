/**
 * Defines the verified native ordinary LEM item pool independently of any facility loot table.
 * Entries are CL-130045 cooked CrGemItemData classes cross-checked against the public LEM catalog.
 */
#pragma once

#ifdef MODLOADER_CLIENT_BUILD
#include <array>
#include <cstddef>
#include <cstdint>

namespace Replay
{
/** Describes the native category of a LEM item as exposed by its item CDO. */
enum class ReplayLemCategory : std::uint8_t
{
    Survival,
    Movement,
    Combat
};

/** Describes the verified game tier used to constrain randomized replacement. */
enum class ReplayLemTier : std::uint8_t
{
    Tier1 = 1,
    Tier2 = 2,
    Tier3 = 3
};

/** Holds one eligible cooked LEM class path and its verified tier and category. */
struct ReplayLemDefinition
{
    const wchar_t* ItemClassPath;
    ReplayLemTier Tier;
    ReplayLemCategory Category;
};

/** Immutable CL-130045 LEM definitions used by coordinated facility loot regeneration. */
class ReplayLemCatalog final
{
public:
    static constexpr std::array<ReplayLemDefinition, 84> EligibleDefinitions{{
        {L"/Game/Chimera/PlayerProgression/Gems/I_CaloriesLossGem.I_CaloriesLossGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_CaloriesLossGemT2.I_CaloriesLossGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_CaloriesLossGemT3.I_CaloriesLossGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ConsumableStatsGem.I_ConsumableStatsGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ConsumableStatsGemT2.I_ConsumableStatsGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ConsumableStatsGemT3.I_ConsumableStatsGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ConsumableToxicityGem.I_ConsumableToxicityGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ConsumableToxicityGemT2.I_ConsumableToxicityGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ConsumableToxicityGemT3.I_ConsumableToxicityGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_DeathItemLossGem.I_DeathItemLossGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_DeathItemLossGemT2.I_DeathItemLossGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_DeathItemLossGemT3.I_DeathItemLossGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_DodgeCostGem.I_DodgeCostGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_DodgeCostGemT2.I_DodgeCostGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_DodgeCostGemT3.I_DodgeCostGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_DoubleJumpCostGem.I_DoubleJumpCostGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_DoubleJumpCostGemT2.I_DoubleJumpCostGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_DoubleJumpCostGemT3.I_DoubleJumpCostGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_EnemyRewardDropGem.I_EnemyRewardDropGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_EnemyRewardDropGemT2.I_EnemyRewardDropGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_EnemyRewardDropGemT3.I_EnemyRewardDropGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_FallDamageGem.I_FallDamageGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_FallDamageGemT2.I_FallDamageGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_FallDamageGemT3.I_FallDamageGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_FogOfWarRadiusGem.I_FogOfWarRadiusGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_FogOfWarRadiusGemT2.I_FogOfWarRadiusGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_FogOfWarRadiusGemT3.I_FogOfWarRadiusGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_FriendlyFireGem.I_FriendlyFireGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_FriendlyFireGemT2.I_FriendlyFireGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_FriendlyFireGemT3.I_FriendlyFireGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_HydrationLossGem.I_HydrationLossGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_HydrationLossGemT2.I_HydrationLossGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_HydrationLossGemT3.I_HydrationLossGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_InfectionGainGem.I_InfectionGainGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_InfectionGainGemT2.I_InfectionGainGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_InfectionGainGemT3.I_InfectionGainGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MaxHealthCombatGem.I_MaxHealthCombatGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MaxHealthCombatGemT2.I_MaxHealthCombatGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MaxHealthCombatGemT3.I_MaxHealthCombatGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MaxHealthSurvivalGem.I_MaxHealthSurvivalGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MaxHealthSurvivalGemT2.I_MaxHealthSurvivalGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MaxHealthSurvivalGemT3.I_MaxHealthSurvivalGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MaxShieldGem.I_MaxShieldGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MaxShieldGemT2.I_MaxShieldGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MaxShieldGemT3.I_MaxShieldGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MaxStaminaGem.I_MaxStaminaGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MaxStaminaGemT2.I_MaxStaminaGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MaxStaminaGemT3.I_MaxStaminaGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MiningDamageGem.I_MiningDamageGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MiningDamageGemT2.I_MiningDamageGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_MiningDamageGemT3.I_MiningDamageGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_NegativeStatsGainGem.I_NegativeStatsGainGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_NegativeStatsGainGemT2.I_NegativeStatsGainGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_NegativeStatsGainGemT3.I_NegativeStatsGainGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ReviveDurationGem.I_ReviveDurationGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ReviveDurationGemT2.I_ReviveDurationGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ReviveDurationGemT3.I_ReviveDurationGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ReviveStatsGem.I_ReviveStatsGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ReviveStatsGemT2.I_ReviveStatsGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ReviveStatsGemT3.I_ReviveStatsGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Survival},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ShieldCooldownGem.I_ShieldCooldownGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ShieldCooldownGemT2.I_ShieldCooldownGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ShieldCooldownGemT3.I_ShieldCooldownGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_SlideStaminaRegenGem.I_SlideStaminaRegenGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_SlideStaminaRegenGemT2.I_SlideStaminaRegenGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_SlideStaminaRegenGemT3.I_SlideStaminaRegenGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_StaminaRegenGem.I_StaminaRegenGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_StaminaRegenGemT2.I_StaminaRegenGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_StaminaRegenGemT3.I_StaminaRegenGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ToolCooldownGem.I_ToolCooldownGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ToolCooldownGemT2.I_ToolCooldownGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ToolCooldownGemT3.I_ToolCooldownGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_WeaponADSSpeedGem.I_WeaponADSSpeedGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_WeaponADSSpeedGemT2.I_WeaponADSSpeedGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_WeaponADSSpeedGemT3.I_WeaponADSSpeedGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_WeaponReloadSpeedGem.I_WeaponReloadSpeedGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_WeaponReloadSpeedGemT2.I_WeaponReloadSpeedGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_WeaponReloadSpeedGemT3.I_WeaponReloadSpeedGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_WeaponSwapSpeedGem.I_WeaponSwapSpeedGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_WeaponSwapSpeedGemT2.I_WeaponSwapSpeedGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_WeaponSwapSpeedGemT3.I_WeaponSwapSpeedGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Combat},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ZiplineSpeedGem.I_ZiplineSpeedGem_C", ReplayLemTier::Tier1, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ZiplineSpeedGemT2.I_ZiplineSpeedGemT2_C", ReplayLemTier::Tier2, ReplayLemCategory::Movement},
        {L"/Game/Chimera/PlayerProgression/Gems/I_ZiplineSpeedGemT3.I_ZiplineSpeedGemT3_C", ReplayLemTier::Tier3, ReplayLemCategory::Movement},
    }};
};
}
#endif
