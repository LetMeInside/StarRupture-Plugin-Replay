/** Declares the authored FE1 definition and its existing runtime entry points. */
#pragma once

struct IPluginSelf;

namespace SDK
{
    class AActor;
    class UCrAbilitySystemComponent;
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

    /** Matches only authored FE1 cells containing actors affected by regeneration. */
    static bool IsResetRelevantCell(const char* cellName);

    /** Verifies the player pawn's FE1 native type before ASC access. */
    static bool IsReadyPlayerPawn(const SDK::AActor* pawn);

    /** Reads the established FE1 native membership predicate for a ready player pawn. */
    static bool TryReadPlayerMembership(const SDK::AActor* pawn, bool& inside);

    /** Reads membership and returns the same validated ASC for bounded occupancy evidence. */
    static bool TryReadPlayerMembershipWithAbilitySystem(const SDK::AActor* pawn,
        bool& inside, SDK::UCrAbilitySystemComponent** abilitySystem);

private:
    /** Routes the borrowed actor to FE1 gameplay first, then to targeted diagnostics. */
    static void ObserveActor(IPluginSelf* self, SDK::AActor* actor);

    /** Reports the FE1 save boundary before marking the existing admission request. */
    static void OnSaveLoaded();
};
}
