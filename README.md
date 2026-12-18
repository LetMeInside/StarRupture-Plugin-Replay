# Replay for StarRupture

![Replay banner featuring the Forgotten Engine](Docs/Images/Banner.jpg)

**RETURN. RECLAIM. REPEAT.**

The Forgotten Engine is not forgotten by its inhabitants.

The Vermin are returning, infection is spreading, and the facility needs you once again.

Return to the Forgotten Engine, restore its systems, recover loot, discover randomized LEMs, and face the original three-wave finale as many times as you dare.

## Features

Replay does more than simply respawn enemies. It regenerates the Forgotten Engine, restoring its challenges, exploration opportunities and rewards for subsequent playthroughs.

### Facility regeneration

- Rearms Vermin spawners throughout the Forgotten Engine.
- Reseeds loot containers and other foundables.
- Regenerates infection growths and cysts.
- Restores door locks and access restrictions.
- Resets the backup generator and Control Panel.
- Rearms all three finale combat waves.
- Preserves the radiation level and previously unlocked world progression.

### Progression and player protection

- Prevents premature use of the red keycard until the initially unpowered Control Room door has been opened.
- Prevents regeneration while players are inside the Forgotten Engine.
- Provides automatic player recovery to prevent softlocks caused by players loading into restricted areas after regeneration.
- Supports existing completed savegames as well as new playthroughs.

### Completion and rewards

- Rewards each participating player with one Greater Tier 3 LEM and 50 Warbonds upon completing a subsequent playthrough.
- Deposits the combined player rewards in the Control Room supply crate.
- Displays a custom completion screen for subsequent playthroughs.
- Automatically regenerates the Forgotten Engine after all players have left the facility and the one-hour gameplay cooldown has elapsed.
- Displays a notification when the Forgotten Engine has been reinfested by Vermin.

**Important:** Before starting the Control Room event, empty the blue supply crate to ensure there is enough room for the event rewards. After completing the event, check the blue supply crate to collect your rewards.

### Native gameplay compatibility

Replay regenerates the actual game state using native game mechanics. A regenerated Forgotten Engine remains playable even if Replay is subsequently uninstalled.

Replay supports solo gameplay, hosted multiplayer sessions and Dedicated Servers.

[![Best Played With MiniMap](Docs/Images/Best-Played-With-MiniMap.jpg)](https://www.nexusmods.com/starrupture/mods/150)

## Reclaim the Forgotten Engine

- **Fight the recolonization.** Ordinary Vermin return and cysts spread infection again. Clear the cysts to open infection-controlled doors the way you did on the first run.
- **Bring the facility back online.** Find and use the native keycards, unlock doors along the original route, and restart the backup generator.
- **Search the facility again.** Containers and dead bodies yield their authored loot again. Eight LEM rewards are randomized within their original tiers, and the four Control Center ammunition boxes are restocked.
- **Reactivate the Engine.** Fabricate the Main Engine Central Core with the original recipe, submit it at the restored device, and survive the original three-wave finale.
- **Earn a repeatable reward.** Each player physically inside the Forgotten Engine when a subsequent finale is completed earns one randomized Greater (Tier 3) LEM and 50 Warbonds in the shared Control Room reward crate. Players divide the rewards themselves; delivery depends on available crate capacity, and the reward is shared per facility completion rather than instanced per player.

## When the Vermin return

An eligible completed save can regenerate as soon as the world is ready, everyone is outside the facility, and it has unloaded. During continuous play, a verified completion and departure start a separate one-hour gameplay cooldown. Revisiting the facility does not pause or restart that cooldown.

If the hour expires while anyone is inside or the relevant parts of the facility are still loaded, regeneration waits until everyone has left and those areas have unloaded. You can repeat the cycle in the same session.

## Play solo or bring a crew

Replay works in single-player, co-op hosted from the game client, and Dedicated Server multiplayer. Install it on the host or Dedicated Server for authoritative gameplay regeneration. Remote players may optionally install the Client Release to receive Replay's custom completion presentation and regeneration notifications. A remote player who joins after startup regeneration has already happened will not receive that earlier regeneration notification. In hosted co-op, other players can clear the facility, use shared keycards, and submit the Main Engine Central Core while the host keeps building back at base. The host or Dedicated Server handles regeneration and saves.

[![Join the MiniMapLib & Mods Discord](Docs/Images/MiniMapLib-Discord-Banner.jpg)](https://discord.gg/ah4ezwnW97)

## Requirements

StarRupture Update 3.

[AlienX Mod Loader](https://www.nexusmods.com/starrupture/mods/89) v1.28.1 or later.

For the best multiplayer experience, we recommend installing Replay on the Host or Dedicated Server and on all connected clients. Installation on remote clients is optional, but enables the best client experience.

## Installation

1. Install AlienX Mod Loader and download the Client Release ZIP for client or hosted play, or the Server Release ZIP for a Dedicated Server, from the repository's Releases page.
2. In Steam, choose Manage > Browse local files for StarRupture. For a Dedicated Server, use its installation folder.
3. Extract the matching ZIP into StarRupture\Binaries\Win64\ModLoader\ on the client or Dedicated Server. Each ZIP places Replay under Plugins\.
4. Start StarRupture or the Dedicated Server and load a world. On a client, use ModLoader at the main menu to load, reload, or unload Replay.

## Configuration

Replay is enabled by default and can be enabled or disabled at any time through its ModLoader configuration.

## Save compatibility

Replay uses StarRupture's normal saves. It resets local progress in the Forgotten Engine while preserving permanent progression, radiation, and later facility unlocks. Always keep a backup of your savefile before using mods.

## Uninstallation

1. Exit StarRupture or stop the Dedicated Server and remove Replay.dll, Replay.pdb, and Replay.json from its ModLoader\Plugins\ folder.
2. Restart the game or Dedicated Server. A Forgotten Engine reset already saved will remain.

## Known limitations

If you interrupt the finale, recovery may restart all three waves after the facility unloads.

**Control Panel interaction:** If you cannot insert the Main Engine Central Core into the Control Panel, press and release the ALT key, then try again. This is a StarRupture keybinding issue, not a Replay issue.

## Software license

You may install and use official compiled Replay releases made available by the copyright holder for their intended purpose with StarRupture.

Copyright (c) 2026 Kian369 (LetMeInside on GitHub). All rights reserved. See the [full Replay Source Available License](LICENSE).

## Technical documentation

See the [technical documentation](Docs/README.md) for architecture, configuration, and compatibility details.

## Source code and contributions

The Replay Source Available License allows limited private copies of the source for personal and educational study. Source reuse, modification, redistribution, or incorporation into other projects requires separate written permission from the copyright holder.

Contributions are subject to review, acceptance of the [Replay CLA](CLA.md), and execution of the required written copyright assignment. See [Contributing to Replay](CONTRIBUTING.md).
