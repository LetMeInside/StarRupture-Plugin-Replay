# World lifecycle and native persistence

## Plugin initialization and retirement

The plugin declares interface 73 with ModLoader's MENU policy for load and unload. Hot reload requires both permissions. The loader applies these permissions outside gameplay, with startup and application shutdown following their own paths.

At initialization Replay validates the mandatory bindings, initializes the config schema, and reads `General.Enabled`. With false it starts no operational service, detour, or observer. With true it starts authority and facility runtime, installs keycard interception and event observers, then starts the Client completion, occupancy and local presentation paths. Failed initialization unwinds the services already started. Enabled shutdown retires callbacks, hooks and artwork before clearing the native tables. Disabled shutdown clears the bindings and releases the borrowed loader interface without shutting down unstarted operational services. Each main-menu reload reads the setting again. [Entry points](../../Src/plugin.cpp)

## Occupancy and regeneration

The Client authority service admits mutations on the current game-thread world after confirming standalone or listen-host ownership through native network mode and the GameMode/GameState pair. The occupancy provider reads the authoritative controller roster and checks participant and pawn readiness against native FE1 membership. One known inside participant blocks admission. An unresolved roster or membership sample also blocks admission. Connected clients can customize eligible local presentation. Their Replay instances perform no authoritative FE1 writes.

There are two admission paths. Save-load admission identifies supported completed native records after experience readiness and waits for known aggregate vacancy and unloaded relevant cells. Live admission starts a separate 3,600-second interval on native gameplay time after verified local completion and qualified departure. Temporary re-entry and unresolved occupancy retain elapsed cooldown. Expiry waits for a new safe admission opportunity with all relevant players outside and the authored reset cells unloaded. A completed attempt retires before another reset may run in the same world load. Cooldown, completion and attempt identities are transient and world-load scoped. [Occupancy provider](../../Src/Facilities/FE1/FE1VacancyOccupancyProvider.cpp) · [Vacancy lifecycle](../../Src/Services/Facility/FacilityVacancyLifecycle.cpp)

## Save ownership and recovery

Replay updates existing native records owned by the game. The scopes include authored enemy completion, doors, infection, generator and station timelines, Mass spawner execution, and foundable inventories. Ordinary reset preflight and the subsequent commit verify identities, native owners, and relevant postconditions. A verified pre-write rejection may allow independent finale disposition. A partial or uncertain native write stops dependent work and protects the attempt against repetition. Those latches do not undo earlier native writes.

The normal first playthrough remains on the native progression path. For Replay saves, the saved FE1 station record distinguishes supported pre-submission and pre-activation stages from terminal completion and uncertain states. Supported incomplete stages restore the authored local station and timeline state when the corresponding actors are ready. A qualifying interrupted finale may be recovered separately after vacancy and unload, resetting the native station/waves to a fresh three-wave start while preserving earlier local objectives. Exact combat position is outside the recovery contract.

The native save system serializes these records without a Replay save format. Permanent Forgotten Engine progression, radiation, and later unlocks remain native. Disabling or removing Replay leaves saved local changes in place. Continued incomplete local progression can depend on Replay's restoration paths. [FE1 progression](../../Src/Facilities/FE1/FE1Progression.cpp) · [FE1 finale](../../Src/Facilities/FE1/FE1Finale.cpp)
