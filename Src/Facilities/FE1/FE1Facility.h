/** Declares the authored FE1 definition and its existing runtime entry points. */
#pragma once

struct IPluginSelf;

namespace SDK
{
    class AActor;
}

namespace Replay
{
struct FacilityDefinition;
struct FacilityRuntimeState;

/** Composes FE1 catalog views, callback routing and one load-scoped state slot. */
class FE1Facility final
{
public:
    /** Returns the immutable FE1 definition for registration. */
    static const FacilityDefinition& Definition();

    /** Returns FE1's single state slot, keyed by its existing world guards. */
    static FacilityRuntimeState& RuntimeState();

    /** Tests an actor's root location against the authored FE1 bounds. */
    static bool ContainsActor(const SDK::AActor* actor);

private:
    /** Reads the existing native player predicate after verifying the pawn class and binding. */
    static bool TryReadPlayerMembership(const SDK::AActor* pawn, bool& inside);

    /** Routes the borrowed actor to FE1 gameplay first, then to targeted diagnostics. */
    static void ObserveActor(IPluginSelf* self, SDK::AActor* actor);

    /** Reports the FE1 save boundary before marking the existing admission request. */
    static void OnSaveLoaded();
};
}
