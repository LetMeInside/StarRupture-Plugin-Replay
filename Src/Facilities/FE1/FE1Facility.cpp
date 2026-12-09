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
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include <algorithm>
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
#ifdef MODLOADER_CLIENT_BUILD
#include "Engine_parameters.hpp"
#endif
#include "GameplayAbilities_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
#ifdef MODLOADER_CLIENT_BUILD
std::array<std::int32_t, 4> FE1Facility::_resetCellNameIndices{};
bool FE1Facility::_resetCellNameIdentityResolutionAttempted = false;
bool FE1Facility::_resetCellNameIdentitiesResolved = false;
#endif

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

    static const SDK::UStruct* playerPawnBaseClass = nullptr;
    const SDK::UStruct* currentClass = pawn->Class;
    for (std::int32_t depth = 0; currentClass != nullptr && depth < 64; ++depth)
    {
        if (currentClass == playerPawnBaseClass
            || (playerPawnBaseClass == nullptr
                && currentClass->GetName() == "CrCharacterPlayerBase"))
        {
            playerPawnBaseClass = currentClass;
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
#ifdef _DEBUG
    FE1Diagnostics diagnostics(self);
    diagnostics.ObserveActor(actor);
#else
    (void)self;
#endif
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
bool FE1Facility::IsResetRelevantCell(const SDK::FName& cellName)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (ResolveResetCellNameIdentities())
    {
        return cellName.Number == 0
            && std::find(_resetCellNameIndices.begin(), _resetCellNameIndices.end(),
                cellName.ComparisonIndex) != _resetCellNameIndices.end();
    }

    const std::string packageName = cellName.ToString();
    return FE1FinaleSpawnerCatalog::IsRelevantCell(packageName.c_str())
        || FE1SpawnerCatalog::IsRelevantCookedCell(packageName);
#else
    (void)cellName;
    return false;
#endif
}

#ifdef MODLOADER_CLIENT_BUILD
/** Converts the four exact FE1 cell names through resident Kismet reflection once. */
bool FE1Facility::ResolveResetCellNameIdentities()
{
    if (_resetCellNameIdentitiesResolved)
    {
        return true;
    }

    if (_resetCellNameIdentityResolutionAttempted)
    {
        return false;
    }

    _resetCellNameIdentityResolutionAttempted = true;

    IPluginSelf* self = FacilityLifecycle::RuntimeSelf();
    if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
        || !NativeApi::BindAssetLookup(*self->hooks->Engine))
    {
        return false;
    }

    const auto& lookup = NativeApi::AssetLookup();
    SDK::UPackage* enginePackage = lookup.FindPackageByName(nullptr, L"/Script/Engine");
    if (enginePackage == nullptr)
    {
        return false;
    }

    auto* stringLibraryClass = static_cast<SDK::UClass*>(
        lookup.FindObjectByName(nullptr, enginePackage, L"KismetStringLibrary", false));
    if (stringLibraryClass == nullptr || stringLibraryClass->ClassDefaultObject == nullptr)
    {
        return false;
    }

    SDK::UFunction* stringToNameFunction = stringLibraryClass->GetFunction(
        "KismetStringLibrary", "Conv_StringToName");
    std::array<std::int32_t, 4> candidateIndices{};
    if (stringToNameFunction == nullptr
        || !ConvertResetCellNames(stringLibraryClass->ClassDefaultObject,
            stringToNameFunction, &candidateIndices))
    {
        return false;
    }

    _resetCellNameIndices = candidateIndices;
    _resetCellNameIdentitiesResolved = true;
    return true;
}

/** Converts each fixed FE1 package name to its scalar FName comparison index. */
bool FE1Facility::ConvertResetCellNames(SDK::UObject* stringLibraryDefaultObject,
    SDK::UFunction* stringToNameFunction, std::array<std::int32_t, 4>* comparisonIndices)
{
    if (stringLibraryDefaultObject == nullptr || stringToNameFunction == nullptr
        || comparisonIndices == nullptr)
    {
        return false;
    }

    const wchar_t* cellNames[] = {
        L"03JM1CC1FKTV1XF8LLAK33GZ6",
        L"AYOFNATHQWXWUMWFVMYXDQWOB",
        L"3805HNIVPJ4QZD0DISUJO4TOI",
        L"LI_FE_1_LD2"};
    for (std::size_t index = 0; index < comparisonIndices->size(); ++index)
    {
        SDK::Params::KismetStringLibrary_Conv_StringToName parameters{};
        parameters.InString = SDK::FString(cellNames[index]);
        const auto originalFlags = stringToNameFunction->FunctionFlags;
        stringToNameFunction->FunctionFlags |= 0x400;
        stringLibraryDefaultObject->ProcessEvent(stringToNameFunction, &parameters);
        stringToNameFunction->FunctionFlags = originalFlags;
        if (parameters.ReturnValue.IsNone() || parameters.ReturnValue.Number != 0)
        {
            return false;
        }

        (*comparisonIndices)[index] = parameters.ReturnValue.ComparisonIndex;
    }

    return true;
}
#endif
}
