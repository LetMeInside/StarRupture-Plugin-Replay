# Replay for StarRupture

![Replay banner featuring the Forgotten Engine](Docs/Images/Banner.jpg)

**RETURN. RECLAIM. REPEAT.**

The Forgotten Engine is not forgotten by its inhabitants.

The Vermin are returning, infection is spreading, and the facility needs you once again.

Return to the Forgotten Engine, restore its systems, recover loot, discover randomized LEMs, and face the original three-wave finale as many times as you dare.

## Reclaim the Forgotten Engine

- **Fight the recolonization.** Ordinary Vermin return and cysts spread infection again. Clear the cysts to open infection-controlled doors the way you did on the first run.
- **Bring the facility back online.** Find and use the native keycards, unlock doors along the original route, and restart the backup generator.
- **Search the facility again.** Containers and dead bodies yield their authored loot again. Eight LEM rewards are randomized within their original tiers, and the four Control Center ammunition boxes are restocked.
- **Reactivate the Engine.** Fabricate the Central Core with the original recipe, submit it at the restored device, and survive the original three-wave finale.
- **Earn a repeatable reward.** Each player physically inside the Forgotten Engine when a subsequent finale is completed earns one randomized Greater (Tier 3) LEM and 50 Warbonds in the shared Control Room reward crate. Players divide the rewards themselves; delivery depends on available crate capacity, and the reward is shared per facility completion rather than instanced per player.

## When the Vermin return

An eligible completed save can regenerate as soon as the world is ready, everyone is outside the facility, and it has unloaded. During continuous play, a verified completion and departure start a separate one-hour gameplay cooldown. Revisiting the facility does not pause or restart that cooldown.

If the hour expires while anyone is inside or the relevant parts of the facility are still loaded, regeneration waits until everyone has left and those areas have unloaded. You can repeat the cycle in the same session.

## Play solo or bring a crew

Replay works in single-player, co-op hosted from the game client, and Dedicated Server multiplayer. Install it on the host or Dedicated Server; joining players do not need to install it. In hosted co-op, other players can clear the facility, use shared keycards, and submit the Central Core while the host keeps building back at base. The host or Dedicated Server handles regeneration and saves.

## Requirements

StarRupture Update 3.

[AlienX Mod Loader](https://www.nexusmods.com/starrupture/mods/89) v1.28.1 or later.

## Installation

1. Install AlienX Mod Loader and download the Client Release ZIP for client or hosted play, or the Server Release ZIP for a Dedicated Server, from the repository's Releases page.
2. In Steam, choose Manage > Browse local files for StarRupture. For a Dedicated Server, use its installation folder.
3. Extract the matching ZIP into StarRupture\Binaries\Win64\ModLoader\ on the client or Dedicated Server. Each ZIP places Replay under Plugins\.
4. Start StarRupture or the Dedicated Server and load a world. On a client, use ModLoader at the main menu to load, reload, or unload Replay.

## Configuration

Replay is enabled by default and can be enabled or disabled at any time through its ModLoader configuration.

## Save compatibility

Replay uses StarRupture's normal saves. It resets local progress in the Forgotten Engine while preserving permanent progression, radiation, and later facility unlocks. Keep a backup before using Replay on a save you care about.

## Uninstallation

1. Exit StarRupture or stop the Dedicated Server and remove Replay.dll, Replay.json, and Replay.pdb from its ModLoader\Plugins\ folder.
2. Restart the game or Dedicated Server. A Forgotten Engine reset already saved will remain.

## Known limitations

If you interrupt the finale, recovery may restart all three waves after the facility unloads.

[![Join the MiniMapLib & Mods Discord](Docs/Images/MiniMapLib-Discord-Banner.jpg)](https://discord.gg/ah4ezwnW97)

## Software license

You may install and use official compiled Replay releases made available by the copyright holder for their intended purpose with StarRupture.

Copyright (c) 2026 Kian369 (LetMeInside on GitHub). All rights reserved. See the [full Replay Source Available License](LICENSE).

## Technical documentation

See the [technical documentation](Docs/README.md) for architecture, configuration, and compatibility details.

## Source code and contributions

The Replay Source Available License allows limited private copies of the source for personal and educational study. Source reuse, modification, redistribution, or incorporation into other projects requires separate written permission from the copyright holder.

Contributions are subject to review, acceptance of the [Replay CLA](CLA.md), and execution of the required written copyright assignment. See [Contributing to Replay](CONTRIBUTING.md).
