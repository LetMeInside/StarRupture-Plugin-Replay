/** Initializes and retires Replay's published native bindings. */
#include "NativeApi.h"
#include "plugin.h"

#ifdef MODLOADER_CLIENT_BUILD
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "CoreUObject_classes.hpp"
#include "CoreUObject_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")
#endif

#include <cstddef>
#include <cstring>

namespace Replay
{
bool NativeApi::_ready = false;

#ifdef MODLOADER_CLIENT_BUILD
static_assert(sizeof(SDK::FName) == 8);
static_assert(sizeof(SDK::EPixelFormat) == 1);
static_assert(sizeof(NativeApi::NativeByteView64) == 16);
static_assert(offsetof(NativeApi::NativeByteView64, Num) == 8);
static_assert(sizeof(NativeApi::NativeEntityHandleView) == 16);
static_assert(offsetof(NativeApi::NativeEntityHandleView, Num) == 8);
static_assert(sizeof(NativeApi::WorldPlayerControllerIterator) == 16);
static_assert(offsetof(NativeApi::WorldPlayerControllerIterator, Index) == 8);

NativeApi::ClientFunctions NativeApi::_functions{};
NativeApi::AssetLookupFunctions NativeApi::_assets{};
#endif

bool NativeApi::Initialize(const ResolvedAddresses& addresses)
{
    _ready = false;
#ifdef MODLOADER_CLIENT_BUILD
    _functions = {};
#endif
    if (!addresses.RequiredReady)
    {
        return false;
    }

#ifdef MODLOADER_CLIENT_BUILD
    ClientFunctions candidate{};
    BindGameplay(candidate, addresses);
    BindFoundables(candidate, addresses);
    BindPresentation(candidate, addresses);
    if (!IsCompleteClientFunctions(candidate))
    {
        return false;
    }
    _functions = candidate;
#endif
    _ready = true;
    return true;
}

bool NativeApi::IsReady()
{
    return _ready;
}

void NativeApi::Shutdown() noexcept
{
#ifdef MODLOADER_CLIENT_BUILD
    _assets = {};
    _functions = {};
#endif
    _ready = false;
}

#ifdef MODLOADER_CLIENT_BUILD
bool NativeApi::VerifyBlueprintInput(const SDK::UFunction* function, BlueprintInputLayout layout)
{
    if (function == nullptr || !(function->FunctionFlags & SDK::EFunctionFlags::BlueprintEvent))
    {
        return false;
    }

    constexpr std::size_t parameterSizeOffset = 0xB6;
    std::uint16_t parameterSize = 0;
    std::memcpy(&parameterSize, reinterpret_cast<const std::uint8_t*>(function) + parameterSizeOffset,
        sizeof(parameterSize));
    const SDK::FProperty* input = nullptr;
    for (const SDK::FField* field = function->ChildProperties; field; field = field->Next)
    {
        const auto* property = static_cast<const SDK::FProperty*>(field);
        if ((property->PropertyFlags & static_cast<std::uint64_t>(SDK::EPropertyFlags::Parm)) == 0)
        {
            continue;
        }
        constexpr auto forbidden = static_cast<std::uint64_t>(SDK::EPropertyFlags::OutParm)
            | static_cast<std::uint64_t>(SDK::EPropertyFlags::ReturnParm)
            | static_cast<std::uint64_t>(SDK::EPropertyFlags::ReferenceParm);
        if (input || (property->PropertyFlags & forbidden) != 0
            || property->ArrayDim != 1 || property->ElementSize != 1 || property->Offset != 0)
        {
            return false;
        }
        input = property;
    }
    if (layout == BlueprintInputLayout::NoParameters)
    {
        return input == nullptr && parameterSize == 0;
    }
    if (!input || !input->ClassPrivate || parameterSize != 1)
    {
        return false;
    }
    const auto propertyClass = input->ClassPrivate->Name.GetRawString();
    if (layout == BlueprintInputLayout::NativeBoolean)
    {
        return propertyClass == "BoolProperty" && input->Name.GetRawString() == "BeginPlay"
            && static_cast<const SDK::FBoolProperty*>(input)->FieldMask == 0xFF
            && static_cast<const SDK::FBoolProperty*>(input)->ByteOffset == 0;
    }
    if (propertyClass != "EnumProperty" || input->Name.GetRawString() != "NewDeviceState")
    {
        return false;
    }
    const auto* enumType = static_cast<const SDK::FEnumProperty*>(input)->Enum;
    return enumType && enumType->GetName() == "ECrMegamachineDeviceState";
}

const NativeApi::ClientFunctions& NativeApi::Functions()
{
    return _functions;
}

const NativeApi::AssetLookupFunctions& NativeApi::AssetLookup()
{
    return _assets;
}

bool NativeApi::BindAssetLookup(const IPluginEngineEvents& engine)
{
    if (!engine.GetStaticFindObjectByNameAddress || !engine.GetFindPackageAddress
        || !engine.GetLoadPackageAddress || !engine.GetPackageFullyLoadAddress)
    {
        return false;
    }
    AssetLookupFunctions candidate{};
    candidate.FindObjectByName = reinterpret_cast<AssetLookupFunctions::FindObject>(
        engine.GetStaticFindObjectByNameAddress());
    candidate.FindPackageByName = reinterpret_cast<AssetLookupFunctions::FindPackage>(
        engine.GetFindPackageAddress());
    candidate.LoadItemPackage = reinterpret_cast<AssetLookupFunctions::LoadPackage>(
        engine.GetLoadPackageAddress());
    candidate.FullyLoadPackage = reinterpret_cast<AssetLookupFunctions::FullyLoad>(
        engine.GetPackageFullyLoadAddress());
    if (!candidate.FindObjectByName || !candidate.FindPackageByName
        || !candidate.LoadItemPackage || !candidate.FullyLoadPackage)
    {
        return false;
    }

    _assets = candidate;
    return true;
}

void NativeApi::BindGameplay(ClientFunctions& candidate, const ResolvedAddresses& addresses)
{
    candidate.MainEngineCompleted = reinterpret_cast<MainEngineCompletedFunction>(addresses.MainEngineCompleted);
    candidate.IsPlayerInForgottenEngine = reinterpret_cast<IsPlayerInForgottenEngineFunction>(addresses.IsPlayerInForgottenEngine);
    candidate.ReadActorNetMode = reinterpret_cast<ReadActorNetModeFunction>(addresses.ReadActorNetMode);
    candidate.GetGameplayTimeSeconds = reinterpret_cast<GetGameplayTimeSecondsFunction>(addresses.GetGameplayTimeSeconds);
    candidate.GetWorldNumPlayerControllers = reinterpret_cast<GetWorldNumPlayerControllersFunction>(
        addresses.GetWorldNumPlayerControllers);
    candidate.GetWorldPlayerControllerIterator = reinterpret_cast<GetWorldPlayerControllerIteratorFunction>(
        addresses.GetWorldPlayerControllerIterator);
    candidate.GetMassEnemySpawnSubsystem = reinterpret_cast<GetMassEnemySpawnSubsystemFunction>(addresses.GetMassEnemySpawnSubsystem);
    candidate.GetMassEnemyAiHandlerSubsystem = reinterpret_cast<GetMassEnemyAiHandlerSubsystemFunction>(addresses.GetMassEnemyAiHandlerSubsystem);
    candidate.GetCrAISpawnRequestSubsystem = reinterpret_cast<GetCrAISpawnRequestSubsystemFunction>(addresses.GetCrAISpawnRequestSubsystem);
    candidate.GetMassEntitySubsystem = reinterpret_cast<GetMassEntitySubsystemFunction>(addresses.GetMassEntitySubsystem);
    candidate.IsMassEntityValid = reinterpret_cast<IsMassEntityValidFunction>(addresses.IsMassEntityValid);
    candidate.BatchDestroyMassEntities = reinterpret_cast<BatchDestroyMassEntitiesFunction>(addresses.BatchDestroyMassEntities);
    candidate.GetSpawnerActiveAiCount = reinterpret_cast<GetSpawnerActiveAiCountFunction>(addresses.GetSpawnerActiveAiCount);
    candidate.EnemySpawnerFragmentType = reinterpret_cast<EnemySpawnerFragmentTypeFunction>(addresses.EnemySpawnerFragmentType);
    candidate.UnregisterExecutedSpawnerGuid = reinterpret_cast<UnregisterExecutedSpawnerGuidFunction>(addresses.UnregisterExecutedSpawnerGuid);
    candidate.HasRequiredCard = reinterpret_cast<HasRequiredCardFunction>(addresses.HasRequiredCard);
    candidate.GetMassSaveSubsystem = reinterpret_cast<GetMassSaveSubsystemFunction>(addresses.GetMassSaveSubsystem);
    candidate.SaveInfectionActorRawData = reinterpret_cast<SaveInfectionActorRawDataFunction>(addresses.SaveInfectionActorRawData);
    candidate.ConstructMapHelper = reinterpret_cast<ConstructMapHelperFunction>(addresses.ConstructMapHelper);
    candidate.RemoveMapEntry = reinterpret_cast<RemoveMapEntryFunction>(addresses.RemoveMapEntry);
    candidate.RemoveExecutedGuid = reinterpret_cast<RemoveExecutedGuidFunction>(addresses.RemoveExecutedGuid);
#ifdef _DEBUG
    candidate.GetWorldTimerManager = reinterpret_cast<GetWorldTimerManagerFunction>(addresses.GetWorldTimerManager);
    candidate.FindTimer = reinterpret_cast<FindTimerFunction>(addresses.FindTimer);
    candidate.ClearTimer = reinterpret_cast<ClearTimerFunction>(addresses.ClearTimer);
#endif
    candidate.LiveDoorWasOpened = addresses.LiveDoorWasOpened;
    candidate.LiveFinishedSpawnerGuids = addresses.LiveFinishedSpawnerGuids;
    candidate.HandlerSpawners = addresses.HandlerSpawners;
    candidate.MassEntityManager = addresses.MassEntityManager;
    candidate.SpawnRequests = addresses.SpawnRequests;
    candidate.MassEntities = addresses.MassEntities;
    candidate.ExecutedSpawnerGuids = addresses.ExecutedSpawnerGuids;
}

void NativeApi::BindFoundables(ClientFunctions& candidate, const ResolvedAddresses& addresses)
{
    candidate.FoundableGetIds = reinterpret_cast<FoundableGetIdsFunction>(addresses.FoundableGetIds);
    candidate.FoundableGetItems = reinterpret_cast<FoundableGetItemsFunction>(addresses.FoundableGetItems);
    candidate.FoundableBuilt = reinterpret_cast<FoundableBuiltFunction>(addresses.FoundableBuilt);
    candidate.FoundableFragment = reinterpret_cast<FoundableFragmentFunction>(addresses.FoundableFragment);
    candidate.FoundableInventoryType = reinterpret_cast<FoundableInventoryTypeFunction>(addresses.FoundableInventoryType);
    candidate.FoundableFragmentType = reinterpret_cast<FoundableFragmentTypeFunction>(addresses.FoundableFragmentType);
    candidate.FoundableStorageType = reinterpret_cast<FoundableStorageTypeFunction>(addresses.FoundableStorageType);
    candidate.FoundableInitialize = reinterpret_cast<FoundableInitializeFunction>(addresses.FoundableInitialize);
    candidate.FoundableCopy = reinterpret_cast<FoundableCopyFunction>(addresses.FoundableCopy);
    candidate.FoundableDestroy = reinterpret_cast<FoundableDestroyFunction>(addresses.FoundableDestroy);
    candidate.FoundableRemove = reinterpret_cast<FoundableRemoveFunction>(addresses.FoundableRemove);
    candidate.FoundableMerge = reinterpret_cast<FoundableMergeFunction>(addresses.FoundableMerge);
    candidate.FoundableInitializeSlots = reinterpret_cast<FoundableInitializeSlotsFunction>(addresses.FoundableInitializeSlots);
    candidate.FoundableAddSlot = reinterpret_cast<FoundableAddSlotFunction>(addresses.FoundableAddSlot);
    candidate.FoundableDirty = reinterpret_cast<FoundableDirtyFunction>(addresses.FoundableDirty);
    candidate.FoundableGenerate = reinterpret_cast<FoundableGenerateFunction>(addresses.FoundableGenerate);
    candidate.FoundableRegister = reinterpret_cast<FoundableRegisterFunction>(addresses.FoundableRegister);
    candidate.FoundableWeakValid = reinterpret_cast<FoundableWeakValidFunction>(addresses.FoundableWeakValid);
    candidate.FoundableOwnership = addresses.FoundableOwnership;
}

void NativeApi::BindPresentation(ClientFunctions& candidate, const ResolvedAddresses& addresses)
{
    candidate.FlowExecute = reinterpret_cast<FlowExecuteFunction>(addresses.FlowExecute);
    candidate.FlowDeactivate = reinterpret_cast<FlowDeactivateFunction>(addresses.FlowDeactivate);
    candidate.PopupExecute = reinterpret_cast<PopupExecuteFunction>(addresses.PopupExecute);
    candidate.WaitFlowEventExecute = reinterpret_cast<WaitFlowEventExecuteFunction>(addresses.WaitFlowEventExecute);
    candidate.ShowInfoPopupWindow = reinterpret_cast<ShowInfoPopupWindowFunction>(addresses.ShowInfoPopupWindow);
    candidate.CreateTransientTexture = reinterpret_cast<CreateTransientTextureFunction>(addresses.CreateTransientTexture);
    candidate.RetainObject = reinterpret_cast<RetainObjectFunction>(addresses.RetainObject);
    candidate.ReleaseObject = reinterpret_cast<ReleaseObjectFunction>(addresses.ReleaseObject);
}

/** Confirms every Client gameplay, completion, presentation and layout binding is present. */
bool NativeApi::IsCompleteClientFunctions(const ClientFunctions& functions)
{
    return functions.IsPlayerInForgottenEngine && functions.ReadActorNetMode && functions.GetGameplayTimeSeconds
        && functions.GetWorldNumPlayerControllers && functions.GetWorldPlayerControllerIterator
        && functions.GetMassEnemySpawnSubsystem && functions.GetMassEnemyAiHandlerSubsystem
        && functions.GetCrAISpawnRequestSubsystem && functions.GetMassEntitySubsystem
        && functions.IsMassEntityValid && functions.UnregisterExecutedSpawnerGuid
        && functions.BatchDestroyMassEntities && functions.GetSpawnerActiveAiCount && functions.EnemySpawnerFragmentType
        && functions.HasRequiredCard && functions.GetMassSaveSubsystem
        && functions.FoundableGetIds && functions.FoundableGetItems
        && functions.FoundableBuilt && functions.FoundableFragment && functions.FoundableInventoryType
        && functions.FoundableFragmentType && functions.FoundableStorageType
        && functions.FoundableInitialize && functions.FoundableCopy && functions.FoundableDestroy
        && functions.FoundableRemove && functions.FoundableMerge && functions.FoundableInitializeSlots
        && functions.FoundableAddSlot && functions.FoundableDirty && functions.FoundableGenerate
        && functions.FoundableRegister && functions.FoundableWeakValid
        && functions.SaveInfectionActorRawData && functions.ConstructMapHelper
        && functions.RemoveMapEntry && functions.RemoveExecutedGuid && functions.MainEngineCompleted
        && functions.FlowExecute && functions.FlowDeactivate && functions.PopupExecute
        && functions.WaitFlowEventExecute
        && functions.ShowInfoPopupWindow
        && functions.CreateTransientTexture && functions.RetainObject && functions.ReleaseObject
        && IsResolvedField(functions.LiveDoorWasOpened)
        && IsResolvedField(functions.LiveFinishedSpawnerGuids)
        && IsResolvedField(functions.HandlerSpawners) && IsResolvedField(functions.MassEntityManager)
        && IsResolvedField(functions.SpawnRequests) && IsResolvedField(functions.FoundableOwnership)
        && IsResolvedField(functions.MassEntities)
        && IsResolvedField(functions.ExecutedSpawnerGuids)
#ifdef _DEBUG
        && functions.GetWorldTimerManager && functions.FindTimer && functions.ClearTimer
#endif
        ;
}

/** Confirms a scanned native field has a usable address offset and storage size. */
bool NativeApi::IsResolvedField(const ResolvedNativeField& field)
{
    return field.Offset >= 0 && field.Size > 0;
}
#endif
}
