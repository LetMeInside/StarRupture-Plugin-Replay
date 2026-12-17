/** Composes FE1 catalogs, membership and existing gameplay entry points. */
#include "FE1Facility.h"
#include "FE1Completion.h"

#include "FE1Diagnostics.h"
#include "FE1FacilityBounds.h"
#include "FE1PlayerRecoveryCatalog.h"
#include "FE1FinaleSpawnerCatalog.h"
#include "FE1SpawnerCatalog.h"
#include "Facilities/FacilityDefinition.h"
#include "Native/NativeApi.h"
#include "FE1Finale.h"
#include "FE1Progression.h"
#include "FE1FoundableCatalog.h"
#include "Services/Regeneration/FoundableRegeneration.h"
#include "plugin_helpers.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include <algorithm>
#include <cstdint>
#include <new>
#include <string>

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#include "Engine_parameters.hpp"
#include "GameplayAbilities_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
std::array<std::int32_t, 4> FE1Facility::_resetCellNameIndices{};
bool FE1Facility::_resetCellNameIdentityResolutionAttempted = false;
bool FE1Facility::_resetCellNameIdentitiesResolved = false;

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
        FE1Finale::IsExactFinaleStation,
        FE1Progression::CaptureLocalCompletionRecord,
        FE1Progression::ObserveLocalCompletion,
        &FE1Completion::FlowPolicy(),
        FE1Progression::ResetPlan,
        FE1Progression::ShouldRestrictRedKeycardShortcut,
        FE1PlayerRecoveryCatalog::Definitions(),
#ifdef _DEBUG
        FE1Progression::ReportKeycardValidation,
        FE1Progression::ClearKeycardDiagnostics,
#endif
#ifdef MODLOADER_CLIENT_BUILD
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
}

/** Checks bounded existing class ancestry without reflected class-object discovery. */
bool FE1Facility::IsReadyPlayerPawn(const SDK::AActor* pawn)
{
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
}

void FE1Facility::ObserveActor(IPluginSelf* self, SDK::AActor* actor)
{
    FE1Progression::ObserveFacilitySpawnerBeginPlay(actor);
#ifdef _DEBUG
    FE1Diagnostics diagnostics(self);
    diagnostics.ObserveActor(actor);
    auto* level = actor != nullptr ? actor->GetLevel() : nullptr;
    auto* actorWorld = level != nullptr
        ? (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) : nullptr;
    FoundableRegeneration::DebugObserveReferenceRepresentation(self, actor, actorWorld);
#else
    (void)self;
#endif
}

void FE1Facility::OnSaveLoaded()
{
    LOG_INFO("Replay: save loaded boundary observed");
#ifdef _DEBUG
    auto* self = GetSelf();
    FoundableRegeneration::DebugObserveReferenceInventory(self,
        FE1FoundableCatalog::Definition(), FacilityInspection::CurrentWorld(self),
        "native save restoration");
#endif
    FE1Progression::MarkSaveLoadRearmPending();
}

/** Tests the actor root's world location against the exact configured 3D bounds. */
bool FE1Facility::ContainsActor(const SDK::AActor* actor)
{
    if (actor == nullptr || (*NativeApi::Functions().Mapped.ActorRootComponent.In(actor)) == nullptr)
    {
        return false;
    }

    const SDK::FVector location = (*NativeApi::Functions().Mapped.ActorRootComponent.In(actor))->K2_GetComponentLocation();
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
    if (ResolveResetCellNameIdentities())
    {
        return cellName.Number == 0
            && std::find(_resetCellNameIndices.begin(), _resetCellNameIndices.end(),
                cellName.ComparisonIndex) != _resetCellNameIndices.end();
    }

    const std::string packageName = cellName.ToString();
    return FE1FinaleSpawnerCatalog::IsRelevantCell(packageName.c_str())
        || FE1SpawnerCatalog::IsRelevantCookedCell(packageName);
}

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
        const auto& functions = NativeApi::Functions();
        PluginMap::ParamsBlock parameters = PluginMap::ParamsBlockOf(
            functions.StringToNameSize,
            { &functions.StringToNameInput, &functions.StringToNameOutput });
        if (!parameters || functions.StringToNameInput.resolvedSize != sizeof(SDK::FString)
            || functions.StringToNameOutput.resolvedSize != sizeof(SDK::FName)
            || functions.FunctionFlagsField.offset < 0
            || functions.FunctionFlagsField.resolvedSize != sizeof(SDK::EFunctionFlags)
            || functions.FunctionFlagsField.offset % alignof(SDK::EFunctionFlags) != 0)
        {
            return false;
        }
        auto* input = parameters.Param("InString");
        auto* output = parameters.Param("ReturnValue");
        const auto inputAddress = reinterpret_cast<std::uintptr_t>(input);
        const auto outputAddress = reinterpret_cast<std::uintptr_t>(output);
        const bool slotsOverlap = inputAddress <= outputAddress
            ? outputAddress - inputAddress < functions.StringToNameInput.resolvedSize
            : inputAddress - outputAddress < functions.StringToNameOutput.resolvedSize;
        if (input == nullptr || output == nullptr
            || slotsOverlap
            || reinterpret_cast<std::uintptr_t>(input) % alignof(SDK::FString) != 0
            || reinterpret_cast<std::uintptr_t>(output) % alignof(SDK::FName) != 0)
        {
            return false;
        }
        ::new (input) SDK::FString(cellNames[index]);
        auto* convertedName = ::new (output) SDK::FName{};
        auto* functionFlags = reinterpret_cast<SDK::EFunctionFlags*>(
            reinterpret_cast<std::uint8_t*>(stringToNameFunction)
                + functions.FunctionFlagsField.offset);
        const auto originalFlags = *functionFlags;
        *functionFlags |= static_cast<SDK::EFunctionFlags>(0x400);
        try
        {
            stringLibraryDefaultObject->ProcessEvent(stringToNameFunction, parameters.Data());
        }
        catch (...)
        {
            *functionFlags = originalFlags;
            return false;
        }
        *functionFlags = originalFlags;
        if (convertedName->IsNone() || convertedName->Number != 0)
        {
            return false;
        }

        (*comparisonIndices)[index] = convertedName->ComparisonIndex;
    }

    return true;
}
}
