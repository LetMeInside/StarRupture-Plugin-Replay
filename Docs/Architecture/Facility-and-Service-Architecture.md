# Facility and service architecture

Replay operates on the game thread inside the current StarRupture Client world. The active facility is Forgotten Engine 1. Its definitions and state are separate from the operations that apply native regeneration.

| Component | Responsibility |
| --- | --- |
| FacilityRegistry and FacilityDefinition | Register the available facility and expose its state, authored cell predicates, membership, progression callbacks, reset plan, and completion policy. |
| FE1Facility, FE1Progression, FE1Finale | Own FE1 authored identities and progression. Classify saved states, coordinate FE1 admission, prepare station and child timelines, and recognize exact FE1 completion. FE1 catalogs supply authored doors, infection, enemies, devices, cells, and loot. |
| FacilityEventBridge and FacilityLifecycle | Route loader actor, world, save, experience, and tick events, and retire per-world state. The Client bridge still calls FE1-specific occupancy, completion validation, and residency entry points. |
| FacilityVacancyLifecycle and FacilityResetCoordinator | Track qualified departure, cooldown and current attempt identity. Coordinate preflight, commit, and handoff through a facility-provided plan. |
| Shared regeneration services | Rearm ordinary spawners, restore doors and infection, reset native timeline-device state, rebuild foundable inventories, and rearm the authored Mass spawner for the Core device. LEM selection uses eight marked FE1 entries and their tier pools. Inventory insertion derives split quantities from effective native `MaxStack`. |
| GameplayAuthorityService and KeycardInterception | Resolve current-world authority and scope additional keycard restrictions to authored replay doors. The native check retains ownership of shared quest-item validation. |
| GameplayCompletionService, CompletionPresentation and CompletionArtwork | Forward original completion, capture facility provenance, and customize eligible local popups. |

The shared services take facility definitions or reset data where appropriate. FE1 is the only registration, and the FE1-specific bridge calls remain part of the current production integration. [Registry](../../Src/Facilities/FacilityRegistry.cpp) · [Definition](../../Src/Facilities/FacilityDefinition.h) · [Reset coordinator](../../Src/Services/Facility/FacilityResetCoordinator.cpp)

## Native bindings

ModLoader invokes `OnPluginLoadHooks` to resolve the required function addresses and native fields. Client bindings include authority-related membership and clock reads, native gameplay reset owners, completion flow, popup text, and texture ownership. Client Debug adds required timer bindings. Unresolved applicable fingerprints stop plugin initialization even with `General.Enabled=false`. The current Server target has no corresponding FE1 native bindings.

`NativeApi` publishes a typed Client table only after validating the complete candidate. The foundable path binds the additional loader-supplied asset lookups at preflight. It uses native asset and inventory operations. Shutdown retires the consumers first and clears the native tables afterward. A failure to install presentation hooks can leave the native popup path active. The presentation fingerprints are still required. [Fingerprint resolver](../../Src/Native/Fingerprints.cpp) · [NativeApi](../../Src/Native/NativeApi.cpp)

## Completion and artwork ownership

The shared completion hook forwards the native completion once. On authority, the exact FE1 terminal callback and a corresponding published station record qualify the local cycle. The local popup is a separate outcome. Known first completion appends a facility inspection paragraph to native text. Known replay completion uses the reactivation text. Unknown provenance retains native wording.

The Client DLL embeds a dedicated completion PNG resource. Replay decodes it lazily, creates a transient texture, and retains one native strong reference for reuse. The native popup receives the image via its brush and continues to own the close callback. Shutdown releases Replay's reference while the native API is still available. Unreal owns the native object and render-resource lifetime. [Completion hook](../../Src/Services/Facility/GameplayCompletionService.cpp) · [Presentation](../../Src/Services/Presentation/CompletionPresentation.cpp) · [Artwork](../../Src/Services/Presentation/CompletionArtwork.cpp)
