# Facility Vacancy Lifecycle Standalone Test

This standalone test compiles the actual production `Src/Services/Facility/FacilityVacancyLifecycle.cpp` with `FacilityVacancyLifecycleTests.cpp`. The only substitute is `Stubs/plugin_helpers.h`, which discards log calls. No admission logic is copied or mocked. The harness defines an empty `SDK::UWorld` token because the production lifecycle uses world pointers only for identity comparisons.

## Run

From the Git repository root (the `Solution` directory), run this single command:

```powershell
& .\Tests\FacilityVacancyLifecycle\Run-FacilityVacancyLifecycleTests.ps1
```

The runner discovers the latest installed Visual Studio instance that includes the MSVC x86/x64 tools via `vswhere.exe`, initializes its x64 compiler environment in a child `cmd.exe`, compiles the production lifecycle translation unit and test harness, and runs the result. It does not modify persistent PATH or system environment variables. Generated objects, executable, and compiler outputs go to a process-specific directory under the user's temporary directory, outside the repository. The test-specific logging include directory is separate from the production `Src` include directory.

## Coverage

The executable checks:

- Native gameplay cooldown expiry, one ticket, duplicate ticket rejection, and current-ticket validation.
- Retry latch reset without resetting cooldown identity or start time.
- Failure-latch preservation and rejection of tickets after world retirement.
- Unknown and Inside occupancy blocking an Outside admission ticket.
- Pending restoration blocking aggregate occupancy for empty and nonempty authoritative rosters.
- Event-driven native login identity tracking, duplicate and concurrent attempts, PostLogin connection handoff, teardown isolation, and world retirement.
- Pending restoration admission protection for empty and populated rosters.
- Saved-character load return is not treated as position readiness; native completion remains unresolved until a qualified boundary is available.
- Semantic FE1 completion policy accepts only known native Active with an available replication helper also reporting Active. Station record presence, operational state, activation, and radiation do not affect Active classification. Inactive original/subsequent classification and its contradictory station evidence checks remain covered separately.
- Identical native and replicated progression evidence maps to the same saved progression classification across Solo, Listen Server, and Dedicated Server hosts, Client and Server targets, and save origins. Runtime authority remains a separate requirement for startup mutation admission.
- Startup and shared coordinator admission use the same production completion predicate. Inactive remains ineligible across generator, station, wave, and pre-completion stages; missing transaction records block before native mutation even when completed progression is classified.
- Inactive FE1 classification accepts only matching native and replicated Inactive state with radiation 0 (original) or 1 (regenerated); unknown radiation and mismatched native evidence remain Unknown.
- Original progression maps to FirstPlaythrough; regenerated and completed progression map to SubsequentPlaythrough; unknown progression remains Unknown.
- Startup eligibility admits only an initialized, same-world authoritative completed save. Original, regenerated, unknown, stale-world, and non-authoritative classifications do not establish an opportunity.
- Genuine completion accepts only a known captured classification and one same-world, same-cycle Inactive-to-Active native transition; unknown provenance, duplicates, stale identities, and incomplete transitions are rejected.
- A loaded completion lifecycle can mark its cycle complete and arm the existing gameplay-clock cooldown while its regeneration attempt identity remains zero.
- Aggregate Outside evidence observed during native completion forwarding is retained and starts the normal cooldown after native completion is accepted.

The executable directly exercises production lifecycle and pure policy code. The runner also performs static source-contract checks for readiness classification, loaded regenerated saves, Red Keycard admission, captured completion classification, coordinator stage ordering, Control Station removal, final native setter placement, failure handling, notification gating and removal of deferred resident restoration. These checks do not execute the coordinator, generated SDK behavior, native spawner requests, native map removal, radiation preservation or runtime event delivery, and cannot establish production compilation or runtime qualification.

The runner also checks foundable commit integrity contracts: package resolution before Mass access, durable target identity without retained fragment pointers, accepted staged quantities and item identities, destination revalidation, authoritative inventory read-back, post-transition verification, and failure containment before retry or success notification. These source-contract checks do not execute Unreal Mass storage operations.
