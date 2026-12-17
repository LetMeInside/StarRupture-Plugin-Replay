# Replay 1.0.0 — Initial Release

Replay makes the Forgotten Engine playable again after a completed playthrough. The facility returns to its native gameplay state so you can restore its systems, recover loot, and face the original three-wave finale again.

## Features

- Regenerates eligible completed saves when the world is ready, players are outside the facility, and its relevant areas have unloaded.
- Restores native Vermin, infection, doors, keycards, the backup generator, foundable loot, and Control Center ammunition supplies.
- Randomizes eight LEM rewards within their authored tiers and preserves the original Central Core recipe and finale.
- Awards one randomized Greater (Tier 3) LEM and 50 Warbonds per eligible player after a subsequent finale completion, subject to shared crate capacity.
- Supports single-player, hosted co-op, and Dedicated Server play. Install Replay on the host or server; joining players do not need it for server-side regeneration.
- Uses the normal one-hour gameplay cooldown after a verified completion and departure. Startup regeneration of eligible completed saves is not subject to that cooldown.

## Requirements and installation

Requires StarRupture Update 3 and AlienX Mod Loader 1.28.1 or later. Install the Client Release for client or hosted play, or the Dedicated Server Release on a Dedicated Server. Extract the package into `StarRupture\\Binaries\\Win64\\ModLoader\\`; the package places Replay in `Plugins\\`. Remote clients do not need Replay installed for authoritative regeneration.

Replay is enabled by default and can be enabled or disabled at any time through its ModLoader configuration.

**Control Panel interaction:** If you cannot insert the Core into the Control Panel, press and release the ALT key, then try again. This is a StarRupture keybinding issue, not a Replay issue.

## Known limitation

If you interrupt the finale, recovery may restart all three waves after the facility unloads.
