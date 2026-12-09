# Initial release

## Facility regeneration

- Regenerate ordinary enemies and restore native infection-clearance progression.
- Restore infection-controlled doors, native keycard and door progression, and the backup generator.
- Restore the native Central Core submission device and retain the original fabrication requirements.
- Replay the original three-wave finale.

## Loot and rewards

- Regenerate authored foundable and dead-body loot.
- Randomize eight authored LEM entries within their original tiers.
- Restock the four Control Center ammunition boxes.
- Respect effective native item stack-size limits.

## Regeneration lifecycle

- Regenerate eligible completed saves and support repeated regeneration in one gameplay session.
- Use an independent one-hour gameplay cooldown that continues across temporary re-entry.
- Defer regeneration until all relevant players leave and the relevant authored cells unload.
- Apply `General.Enabled` at plugin initialization, main-menu reload, or application restart.

## Multiplayer

- Support standalone and hosted co-op in StarRupture Update 3.
- Allow remote players to replay FE1 independently of the host character.
- Preserve native shared quest-item behavior.
- Allow connected clients to participate without Replay installed.

## Persistence and compatibility

- Require AlienX Mod Loader v1.27.0 or later.
- Preserve permanent global progression, radiation, and subsequent facility unlocks.
- Restore supported incomplete local replay stages.
- Recover qualifying interrupted finales by restarting the original three-wave sequence.

## Presentation

- Display Replay artwork in matching FE1 completion popups, including on Replay-enabled connected clients.
- Distinguish original and replay completion messages when classification is available.

## Known limitations

- An interrupted finale may restart from the first wave. Exact mid-combat continuation is unsupported.
- Dedicated Server support is not currently available and is planned for a future release.
- Incomplete local replay progress may not survive plugin removal.

## Subsequent FE1 playthroughs

- Award one randomized Greater (Tier 3) LEM and 50 Warbonds per eligible participant for a successful subsequent finale completion. Rewards go to the shared Control Room crate for players to divide, subject to its available inventory capacity.
- Shorten the subsequent-playthrough completion sequence while preserving the native popup and close behavior.
- Continue facility regeneration after subsequent completions, including natural finale handoff and supported incomplete replay save restoration.
- Reduce idle gameplay work and correct the reported periodic frame stutters.
