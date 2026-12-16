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
- Semantic FE1 completion policy accepts only global Active with the exact station record in native Running state and activation true; it rejects absent or contradictory progression/station evidence. Checkpoint values and finale door states are not completion inputs.

The executable directly exercises production lifecycle and pure policy code. The runner also performs static source-contract checks for `FE1Progression`, the event bridge, coordinator stage ordering, Control Station removal, final native setter placement, failure handling, notification gating and removal of deferred resident restoration. These checks do not execute the coordinator, generated SDK behavior, native spawner requests, native map removal, radiation preservation or runtime event delivery, and cannot establish production compilation or runtime qualification.
