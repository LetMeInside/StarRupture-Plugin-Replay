# Configuration, builds, and diagnostics

## Configuration reference

ModLoader owns configuration storage. The entries below use exact section and key names. Bare Debug and Release are Server-targeted configurations.

| Setting | Type and default | Client applicability | Server applicability | Effect and application timing |
| --- | --- | --- | --- | --- |
| `[General] Enabled` | Boolean, `true` | Debug and Release | Debug and Release | False keeps all Replay operational hooks, observers, and services inactive. Previously saved changes remain. Reload at the main menu or restart to apply. Server has no supported gameplay path. |
| `[Debug] DisableCommonAliens` | Boolean, `false` | Debug | Debug schema only | Preserves applicable ordinary vent completion records and suppresses eligible non-finale spawn timers. Read at ordinary reset and affected spawner observation, with no plugin reload needed. The Server schema has no gameplay consumer. |
| `[Debug] DisableDoorResets` | Boolean, `false` | Debug | Absent | Skips the facility-local door reset and Replay-specific RedKeycard restrictions. Native validation still runs. Read at reset and applicable keycard checks, with no plugin reload needed. |
| `[Debug] EnableShortCooldown` | Boolean, `false` | Debug | Absent | Uses 60 gameplay seconds for the live regeneration cooldown when true and 3,600 when false. Read while the cooldown is armed, with no plugin reload needed. A change applies to the elapsed time already recorded for that cooldown. |

Debug options can act only when the plugin is enabled. Both Release targets compile them out. Client Debug also has diagnostics for keycard decisions and native spawn suppression. The legacy Debug value `DisableCommonAliens=on` is migrated when the loader exposes it as a string during config initialization. [Configuration schema](../../Src/Config/Config.cpp)

## Build and compatibility

The minimum supported Client loader release is AlienX Mod Loader v1.27.0 for StarRupture Update 3 Client CL-130045. Replay declares plugin interface 73 and MENU load and unload. Source review of the production call sites against the SDK interface layout found no use above interface 73: the Client path uses the v72 native resolution/Game-SDK globals and network-mode APIs, plus the v73 reload policy helpers; the used engine callbacks and game-thread dispatch are older interface members. The production project sets `PLUGIN_NEEDS_INTERFACE=73` for every configuration, so the declared interface matches the highest interface actually required. The v1.27.0 tagged loader compatibility documentation exposes the required Client build/map baseline and enforces the MENU policy; v1.27.0 is the first published loader built against CL-130045 with the matching built-in map and layout table. Earlier releases did not ship that Client SDK and layout baseline. The in-game README browser is a separate capability introduced with v1.28.0 and is not used by Replay. [v1.27.0 release](https://github.com/StarRupture-ModLoader/StarRupture-ModLoader/releases/tag/v1.27.0) · [Tagged Client compatibility documentation](https://github.com/StarRupture-ModLoader/StarRupture-ModLoader/blob/v1.27.0/VersionMap.md) · [v1.28.0 browser release](https://github.com/StarRupture-ModLoader/StarRupture-ModLoader/releases/tag/v1.28.0)

Open `Replay.sln` in Visual Studio with MSVC v143, the Windows 10 SDK target, and C++20 support. The shared StarRupture Plugin SDK must include its game SDK headers and build metadata. `Replay.props` selects the Client or Server include paths and defaults the SDK root to the shared sibling installation outside the Replay project. CI supplies its checkout path. The project property `ReplayNeedsInterface` supplies the compiler's `PLUGIN_NEEDS_INTERFACE` and the workflow's interface check. The SDK maps that define to the exported declared interface.

| x64 configurations | SDK target | Use |
| --- | --- | --- |
| Client Debug, Client Release | Client | Builds for Update 3 CL-130045. Client Release is the downloadable gameplay target. |
| Debug, Release | Server | Existing Server-targeted configurations. |
| Server Debug, Server Release | Server | Existing explicit Server-targeted configurations. |

Dedicated Server Update 2 is unsupported. Functional Dedicated Server Update 3 support requires its executable, SDK, and native evidence. Server configurations and packaging remain available for development. The workflow currently packages only Client Release. The downloadable archive stages the DLL, PDB and manifest sidecar under `Plugins/`. Completion artwork is embedded in the Client DLL. README artwork under `Docs/Images/` is a repository asset. [Project properties](../../Src/Replay.props) · [Build workflow](../../.github/workflows/build.yml)

## Diagnostics

- Start with `ModLoader/Logs/ModLoader.log`. Confirm the game and loader build, plugin mode, and either `Replay: initialization complete` or `Replay: disabled by configuration; gameplay and presentation services inactive`.
- If initialization fails, use the stage and native binding messages to identify SDK, game-build, configuration, or loader-interface mismatches.
- Follow reset batch summaries, cooldown identity, occupancy transitions, terminal checkpoint and authoritative publication for the same world load. A prepared reset is separate from the later streamed gameplay result.
- Preserve the log and starting save when a batch reports partial or uncertain writes. Use the attempt identity to correlate subsequent behavior.
- Missing Replay popup text can reflect unknown provenance. A presentation hook or texture creation warning can explain fallback to native presentation. Use in-game observation to confirm image and popup behavior.
