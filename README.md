# Replay for StarRupture

![Replay banner featuring the Forgotten Engine](Docs/Images/Banner.jpg)

**RETURN. RECLAIM. REPEAT.**

The Forgotten Engine is not forgotten by its inhabitants.

The Vermin are returning, infection is spreading, and the facility needs you once again.

Return to Forgotten Engine 1, restore its systems, recover loot, discover randomized LEMs, and face the original three-wave finale as many times as you dare.

## Reclaim the Forgotten Engine

- **Fight the recolonization.** Ordinary Vermin return and cysts spread infection again. Clear the cysts to open infection-controlled doors the way you did on the first run.
- **Bring the facility back online.** Find and use the native keycards, unlock doors along the original route, and restart the backup generator.
- **Search the facility again.** Containers and dead bodies yield their authored loot again. Eight LEM rewards are randomized within their original tiers, and the four Control Center ammunition boxes are restocked.
- **Reactivate the Engine.** Fabricate the Central Core with the original recipe, submit it at the restored device, and survive the original three-wave finale.
- **Earn a repeatable reward.** Each player physically inside Forgotten Engine 1 when a subsequent finale is completed earns one randomized Greater (Tier 3) LEM and 50 Warbonds in the shared Control Room reward crate. Players divide the rewards themselves; delivery depends on available crate capacity, and the reward is shared per facility completion rather than instanced per player.
- **See the results.** Replay adds its artwork to the FE1 completion popup and shows a message for your first clear or a successful replay when it can identify the run.

## When the Vermin return

An eligible completed save can regenerate as soon as the world is ready, everyone is outside FE1, and the facility has unloaded. During continuous play, a verified completion and departure start a separate one-hour gameplay cooldown. Revisiting the facility does not pause or restart that cooldown.

If the hour expires while anyone is inside or the relevant parts of the facility are still loaded, regeneration waits until everyone has left and those areas have unloaded. You can repeat the cycle in the same session.

## Play solo or bring a crew

Replay works in standalone play and in a co-op session hosted from the game client. Install it on the host. Other players can clear FE1, use shared keycards, and submit the Central Core while the host keeps building back at base.

Joining players can play without Replay. Installing it on a connected client can customize that player's local completion popup. The host handles regeneration and saves.

## Requirements

StarRupture Update 3.

[AlienX Mod Loader](https://www.nexusmods.com/starrupture/mods/89) v1.27.0 or later.

## Installation

1. Install AlienX Mod Loader and download the Replay Client Release ZIP.
2. In Steam, choose Manage > Browse local files for StarRupture.
3. Extract the ZIP into StarRupture\Binaries\Win64\ModLoader\ so its Plugins folder places Replay.dll, Replay.json, and Replay.pdb under ModLoader\Plugins\.
4. Start StarRupture and load a world. Use ModLoader at the main menu to load, reload, or unload Replay.

Open the repository's Releases page to download the Replay Client Release ZIP.

## Configuration

General.Enabled defaults to true. Set it to false in Replay's ModLoader configuration to disable gameplay changes and custom completion popups. Reload Replay from the main menu or restart the game to apply the change. Disabling Replay leaves facility changes already saved in place.

## Save compatibility

Replay uses StarRupture's normal saves. It resets local Forgotten Engine 1 progress while preserving permanent progression, radiation, and later facility unlocks. Keep a backup before using Replay on a save you care about.

## Uninstallation

1. Finish your current replay and save if possible. Keep a pre-Replay backup if you want to restore the earlier local state.
2. Exit StarRupture and remove Replay.dll, Replay.json, and Replay.pdb from ModLoader\Plugins\.
3. Restart the game and load your save. Local changes already saved can remain. Incomplete replay progress may depend on Replay.

## Known limitations

Replay supports Forgotten Engine 1. Dedicated Server support is not currently available and is planned for a future release.

If you interrupt the finale, recovery may restart all three waves after the facility unloads.

## Troubleshooting and support

If FE1 hasn't regenerated, check that the save is eligible and any active cooldown has elapsed. Have every player leave and move far enough away for the facility to unload.

If Replay doesn't load, make sure Steam has updated StarRupture to Update 3, check that AlienX Mod Loader is v1.27.0 or later, and verify the install path. When reporting an issue, include your ModLoader version, whether you were playing solo or hosting, your save stage, and the relevant excerpt from ModLoader\Logs\ModLoader.log.

Use the repository's Issues tab to report a problem.

## Software license

You may install and use official compiled Replay releases made available by the copyright holder for their intended purpose with StarRupture.

Copyright (c) 2026 Kian369 (LetMeInside on GitHub). All rights reserved. See the [full Replay Source Available License](LICENSE).

## Technical documentation

See the [technical documentation](Docs/README.md) for architecture, configuration, and compatibility details.

## Source code and contributions

The Replay Source Available License allows limited private copies of the source for personal and educational study. Source reuse, modification, redistribution, or incorporation into other projects requires separate written permission from the copyright holder.

Contributions are subject to review, acceptance of the [Replay CLA](CLA.md), and execution of the required written copyright assignment. See [Contributing to Replay](CONTRIBUTING.md).
