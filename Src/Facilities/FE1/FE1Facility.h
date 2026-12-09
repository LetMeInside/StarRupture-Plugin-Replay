/** Declares the authored FE1 definition and its existing runtime entry points. */
#pragma once

#include <array>
#include <cstdint>

struct IPluginSelf;

namespace SDK
{
    class AActor;
    class UCrAbilitySystemComponent;
    class FName;
#ifdef MODLOADER_CLIENT_BUILD
    class UFunction;
    class UObject;
#endif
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

    /** Matches authored FE1 reset cells by their cached native FName identities. */
    static bool IsResetRelevantCell(const SDK::FName& cellName);

    /** Verifies the player pawn's FE1 native type before ASC access. */
    static bool IsReadyPlayerPawn(const SDK::AActor* pawn);

    /** Reads the established FE1 native membership predicate for a ready player pawn. */
    static bool TryReadPlayerMembership(const SDK::AActor* pawn, bool& inside);

    /** Reads membership and returns the same validated ASC for bounded occupancy evidence. */
    static bool TryReadPlayerMembershipWithAbilitySystem(const SDK::AActor* pawn,
        bool& inside, SDK::UCrAbilitySystemComponent** abilitySystem);

private:
#ifdef MODLOADER_CLIENT_BUILD
    /** Resolves the four authored reset cell names once without generated StaticClass lookup. */
    static bool ResolveResetCellNameIdentities();

    /** Converts fixed names through borrowed Kismet objects and returns scalar FName indices.
     * @param stringLibraryDefaultObject Borrowed Kismet CDO valid for this synchronous call.
     * @param stringToNameFunction Borrowed resident UFunction valid for this synchronous call.
     * @param comparisonIndices Receives the four validated zero-number name-pool indices.
     * @return True when every name converts to a non-None FName with Number zero.
     */
    static bool ConvertResetCellNames(SDK::UObject* stringLibraryDefaultObject,
        SDK::UFunction* stringToNameFunction, std::array<std::int32_t, 4>* comparisonIndices);

    static std::array<std::int32_t, 4> _resetCellNameIndices;
    static bool _resetCellNameIdentityResolutionAttempted;
    static bool _resetCellNameIdentitiesResolved;
#endif

    /** Routes the borrowed actor to FE1 gameplay first, then to targeted diagnostics. */
    static void ObserveActor(IPluginSelf* self, SDK::AActor* actor);

    /** Reports the FE1 save boundary before marking the existing admission request. */
    static void OnSaveLoaded();
};
}
