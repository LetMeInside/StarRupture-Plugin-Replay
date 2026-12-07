/** Composes FE1 catalogs, membership and existing gameplay entry points. */
#include "FE1Facility.h"
#include "FE1Completion.h"

#include "FE1Diagnostics.h"
#include "FE1FacilityBounds.h"
#include "FE1FinaleSpawnerCatalog.h"
#include "FE1SpawnerCatalog.h"
#include "Facilities/FacilityDefinition.h"
#include "Native/NativeApi.h"
#include "FE1Finale.h"
#include "FE1Progression.h"
#include "plugin_helpers.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include <cstdint>
#include <string>

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#include "GameplayAbilities_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
const FacilityDefinition& FE1Facility::Definition()
{
    static const FacilityDefinition definition{
        FacilityId::FE1,
        FE1FinaleSpawnerCatalog::GuidWords(),
        FE1FinaleSpawnerCatalog::IsRelevantCell,
        FE1SpawnerCatalog::IsRelevantCookedCell,
        TryReadPlayerMembership,
        ObserveActor,
        FE1Progression::CancelSaveLoadRearm,
        OnSaveLoaded,
        FE1Progression::StartPendingSaveLoadRearm,
        RuntimeState,
        FE1Progression::OnRegenerationCooldownAdmission,
#ifdef MODLOADER_CLIENT_BUILD
        FE1Progression::CaptureLocalCompletionRecord,
        FE1Progression::ObserveLocalCompletion,
        FE1Progression::ResetPlan,
        FE1Progression::ShouldRestrictRedKeycardShortcut,
#ifdef _DEBUG
        FE1Progression::ReportKeycardValidation,
        FE1Progression::ClearKeycardDiagnostics,
#endif
        &FE1Completion::Policy(),
#endif
    };
    return definition;
}

FacilityRuntimeState& FE1Facility::RuntimeState()
{
    static FacilityRuntimeState state;
    return state;
}

bool FE1Facility::TryReadPlayerMembership(const SDK::AActor* pawn, bool& inside)
{
    return TryReadPlayerMembershipWithAbilitySystem(pawn, inside, nullptr);
}

bool FE1Facility::TryReadPlayerMembershipWithAbilitySystem(const SDK::AActor* pawn,
    bool& inside, SDK::UCrAbilitySystemComponent** abilitySystemOut)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (abilitySystemOut != nullptr)
    {
        *abilitySystemOut = nullptr;
    }

    if (!IsReadyPlayerPawn(pawn))
    {
        return false;
    }

    const auto* player = static_cast<const SDK::ACrCharacterPlayerBase*>(pawn);
    SDK::UCrAbilitySystemComponent* abilitySystem = player->GetCrAbilitySystemComponent();
    if (abilitySystem == nullptr || abilitySystem->OwnerActor != pawn
        || abilitySystem->AvatarActor != pawn)
    {
        return false;
    }

    inside = NativeApi::Functions().IsPlayerInForgottenEngine(player);
    if (abilitySystemOut != nullptr)
    {
        *abilitySystemOut = abilitySystem;
    }
    return true;
#else
    (void)pawn;
    (void)inside;
    (void)abilitySystemOut;
    return false;
#endif
}

/** Checks bounded existing class ancestry without reflected class-object discovery. */
bool FE1Facility::IsReadyPlayerPawn(const SDK::AActor* pawn)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (pawn == nullptr || pawn->Class == nullptr)
    {
        return false;
    }

    const SDK::UStruct* currentClass = pawn->Class;
    for (std::int32_t depth = 0; currentClass != nullptr && depth < 64; ++depth)
    {
        if (currentClass->GetName() == "CrCharacterPlayerBase")
        {
            return true;
        }

        currentClass = currentClass->SuperStruct;
    }

    return false;
#else
    (void)pawn;
    return false;
#endif
}

void FE1Facility::ObserveActor(IPluginSelf* self, SDK::AActor* actor)
{
    FE1Progression::ObserveFacilitySpawnerBeginPlay(actor);
    FE1Finale::ObserveFacilityTimelineBeginPlay(actor);
    FE1Diagnostics diagnostics(self);
    diagnostics.ObserveActor(actor);
}

void FE1Facility::OnSaveLoaded()
{
    LOG_INFO("Replay: save-loaded boundary; FE ordinary-spawner proof request marked pending");
    FE1Progression::MarkSaveLoadRearmPending();
}

/** Tests the actor root's world location against the exact configured 3D bounds. */
bool FE1Facility::ContainsActor(const SDK::AActor* actor)
{
    if (actor == nullptr || actor->RootComponent == nullptr)
    {
        return false;
    }

    const SDK::FVector location = actor->RootComponent->K2_GetComponentLocation();
    return location.X >= FE1FacilityBounds::MinimumX
        && location.X < FE1FacilityBounds::MaximumX
        && location.Y >= FE1FacilityBounds::MinimumY
        && location.Y < FE1FacilityBounds::MaximumY
        && location.Z >= FE1FacilityBounds::MinimumZ
        && location.Z < FE1FacilityBounds::MaximumZ;
}

/** Includes authored ordinary and finale cells affected by the existing reset plan. */
bool FE1Facility::IsResetRelevantCell(const char* cellName)
{
    return FE1FinaleSpawnerCatalog::IsRelevantCell(cellName)
        || (cellName != nullptr && FE1SpawnerCatalog::IsRelevantCookedCell(cellName));
}
}
