/** Initializes and retires Replay's published native bindings. */
#include "NativeApi.h"
#include "plugin.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "CoreUObject_classes.hpp"
#include "CoreUObject_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#include <cstddef>
#include <cstring>

namespace Replay
{
bool NativeApi::_ready = false;

static_assert(sizeof(SDK::FName) == 8);
static_assert(sizeof(SDK::EPixelFormat) == 1);
static_assert(sizeof(NativeApi::NativeByteView64) == 16);
static_assert(offsetof(NativeApi::NativeByteView64, Num) == 8);
static_assert(sizeof(NativeApi::NativeEntityHandleView) == 16);
static_assert(offsetof(NativeApi::NativeEntityHandleView, Num) == 8);
static_assert(sizeof(NativeApi::WorldPlayerControllerIterator) == 16);
static_assert(offsetof(NativeApi::WorldPlayerControllerIterator, Index) == 8);

NativeApi::NativeFunctions NativeApi::_functions{};
NativeApi::AssetLookupFunctions NativeApi::_assets{};

bool NativeApi::Initialize(const ResolvedAddresses& addresses)
{
    _ready = false;
    _functions = {};
    if (!addresses.RequiredReady)
    {
        return false;
    }

    NativeFunctions candidate{};
    BindGameplay(candidate, addresses);
    BindFoundables(candidate, addresses);
    candidate.StringToNameSize = addresses.StringToNameSize;
    candidate.StringToNameInput = addresses.StringToNameInput;
    candidate.StringToNameOutput = addresses.StringToNameOutput;
    candidate.StringToTextSize = addresses.StringToTextSize;
    candidate.StringToTextInput = addresses.StringToTextInput;
    candidate.StringToTextOutput = addresses.StringToTextOutput;
#ifdef _DEBUG
    candidate.StorageEmptySize = addresses.StorageEmptySize;
    candidate.StorageEmptyOutput = addresses.StorageEmptyOutput;
#endif
    candidate.FoundableVisibilitySize = addresses.FoundableVisibilitySize;
    candidate.FoundableVisibilityInput = addresses.FoundableVisibilityInput;
    candidate.LevelActorsField = addresses.LevelActorsField;
    candidate.FunctionFlagsField = addresses.FunctionFlagsField;
    candidate.ChildPropertiesField = addresses.ChildPropertiesField;
    candidate.ParmsSizeField = addresses.ParmsSizeField;
    candidate.Mapped = addresses.Mapped;
#ifdef MODLOADER_CLIENT_BUILD
    BindPresentation(candidate, addresses);
#endif
    if (!IsCompleteNativeFunctions(candidate))
    {
        return false;
    }
    _functions = candidate;
    _ready = true;
    return true;
}

bool NativeApi::IsReady()
{
    return _ready;
}

void NativeApi::Shutdown() noexcept
{
    Fingerprints::RetireLateFields();
    _assets = {};
    _functions = {};
    _ready = false;
}

bool NativeApi::VerifyBlueprintInput(const SDK::UFunction* function, BlueprintInputLayout layout)
{
    const auto& fields = Functions();
    if (function == nullptr || fields.FunctionFlagsField.offset < 0
        || fields.FunctionFlagsField.resolvedSize != sizeof(SDK::EFunctionFlags)
        || fields.FunctionFlagsField.offset % alignof(SDK::EFunctionFlags) != 0
        || fields.ChildPropertiesField.offset < 0
        || fields.ChildPropertiesField.resolvedSize != sizeof(const SDK::FField*)
        || fields.ChildPropertiesField.offset % alignof(const SDK::FField*) != 0
        || fields.ParmsSizeField.offset < 0
        || fields.ParmsSizeField.resolvedSize != sizeof(std::uint16_t)
        || fields.ParmsSizeField.offset % alignof(std::uint16_t) != 0)
    {
        return false;
    }
    const auto* functionBytes = reinterpret_cast<const std::uint8_t*>(function);
    const auto* functionFlags = reinterpret_cast<const SDK::EFunctionFlags*>(
        functionBytes + fields.FunctionFlagsField.offset);
    if ((*functionFlags & SDK::EFunctionFlags::BlueprintEvent) == 0)
    {
        return false;
    }
    std::uint16_t parameterSize = 0;
    std::memcpy(&parameterSize, functionBytes + fields.ParmsSizeField.offset, sizeof(parameterSize));
    const SDK::FProperty* input = nullptr;
    const SDK::FField* field = nullptr;
    std::memcpy(&field, functionBytes + fields.ChildPropertiesField.offset, sizeof(field));
    for (; field; field = field->Next)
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
    if (!input || !input->ClassPrivate || parameterSize != 1
        || input->Offset < 0 || input->ArrayDim != 1 || input->ElementSize != 1
        || static_cast<std::uint32_t>(input->Offset) > parameterSize
        || static_cast<std::uint32_t>(input->ElementSize) > parameterSize
            - static_cast<std::uint32_t>(input->Offset))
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

bool NativeApi::ResolveFoundableVisibilityParameters(IPluginSelf* self)
{
    return Fingerprints::ResolveFoundableVisibilityParameters(
        self, _functions.FoundableVisibilitySize, _functions.FoundableVisibilityInput);
}

const NativeApi::NativeFunctions& NativeApi::Functions()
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

void NativeApi::BindGameplay(NativeFunctions& candidate, const ResolvedAddresses& addresses)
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
    candidate.LiveDoorClassSize = addresses.LiveDoorClassSize;
    candidate.LiveFinishedSpawnerGuids = addresses.LiveFinishedSpawnerGuids;
    candidate.SpawnerFinishedFlag = addresses.SpawnerFinishedFlag;
    candidate.SpawnerFragmentSize = addresses.SpawnerFragmentSize;
    candidate.HandlerSpawners = addresses.HandlerSpawners;
    candidate.MassEntityManager = addresses.MassEntityManager;
    candidate.SpawnRequests = addresses.SpawnRequests;
    candidate.MassEntities = addresses.MassEntities;
    candidate.ExecutedSpawnerGuids = addresses.ExecutedSpawnerGuids;
}

void NativeApi::BindFoundables(NativeFunctions& candidate, const ResolvedAddresses& addresses)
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
    candidate.FoundableDirty = reinterpret_cast<FoundableDirtyFunction>(addresses.FoundableDirty);
    candidate.FoundableGenerate = reinterpret_cast<FoundableGenerateFunction>(addresses.FoundableGenerate);
    candidate.FoundableRegister = reinterpret_cast<FoundableRegisterFunction>(addresses.FoundableRegister);
    candidate.FoundableWeakValid = reinterpret_cast<FoundableWeakValidFunction>(addresses.FoundableWeakValid);
    candidate.FoundableOwnership = addresses.FoundableOwnership;
}

#ifdef MODLOADER_CLIENT_BUILD
void NativeApi::BindPresentation(NativeFunctions& candidate, const ResolvedAddresses& addresses)
{
    candidate.FlowExecute = reinterpret_cast<FlowExecuteFunction>(addresses.FlowExecute);
    candidate.FlowDeactivate = reinterpret_cast<FlowDeactivateFunction>(addresses.FlowDeactivate);
    candidate.FlowCurrentEventIndex = addresses.FlowCurrentEventIndex;
    candidate.FlowActive = addresses.FlowActive;
    candidate.FlowSubsystemSize = addresses.FlowSubsystemSize;
    candidate.PopupExecute = reinterpret_cast<PopupExecuteFunction>(addresses.PopupExecute);
    candidate.WaitFlowEventExecute = reinterpret_cast<WaitFlowEventExecuteFunction>(addresses.WaitFlowEventExecute);
    candidate.ShowInfoPopupWindow = reinterpret_cast<ShowInfoPopupWindowFunction>(addresses.ShowInfoPopupWindow);
    candidate.CreateTransientTexture = reinterpret_cast<CreateTransientTextureFunction>(addresses.CreateTransientTexture);
    candidate.RetainObject = reinterpret_cast<RetainObjectFunction>(addresses.RetainObject);
    candidate.ReleaseObject = reinterpret_cast<ReleaseObjectFunction>(addresses.ReleaseObject);
}
#endif

/** Confirms every generally required binding and the applicable presentation bindings. */
bool NativeApi::IsCompleteNativeFunctions(const NativeFunctions& functions)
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
        && functions.FoundableRemove && functions.FoundableMerge && functions.FoundableDirty
        && functions.FoundableGenerate
        && functions.FoundableRegister && functions.FoundableWeakValid
        && PluginMap::IsResolved(functions.StringToNameSize)
        && PluginMap::IsResolved(functions.StringToNameInput)
        && PluginMap::IsResolved(functions.StringToNameOutput)
        && PluginMap::IsResolved(functions.LevelActorsField)
        && functions.LevelActorsField.resolvedSize == sizeof(UC::TArray<SDK::AActor*>)
        && functions.LevelActorsField.offset % alignof(UC::TArray<SDK::AActor*>) == 0
        && PluginMap::IsResolved(functions.FunctionFlagsField)
        && functions.FunctionFlagsField.resolvedSize == sizeof(SDK::EFunctionFlags)
        && functions.FunctionFlagsField.offset % alignof(SDK::EFunctionFlags) == 0
        && PluginMap::IsResolved(functions.ChildPropertiesField)
        && functions.ChildPropertiesField.resolvedSize == sizeof(SDK::FField*)
        && functions.ChildPropertiesField.offset % alignof(SDK::FField*) == 0
        && PluginMap::IsResolved(functions.ParmsSizeField)
        && functions.ParmsSizeField.resolvedSize == sizeof(std::uint16_t)
        && functions.ParmsSizeField.offset % alignof(std::uint16_t) == 0
        && functions.SaveInfectionActorRawData && functions.ConstructMapHelper
        && functions.RemoveMapEntry && functions.RemoveExecutedGuid && functions.MainEngineCompleted
#ifdef MODLOADER_CLIENT_BUILD
        && PluginMap::IsResolved(functions.StringToTextSize)
        && PluginMap::IsResolved(functions.StringToTextInput)
        && PluginMap::IsResolved(functions.StringToTextOutput)
        && functions.FlowExecute && functions.FlowDeactivate && functions.PopupExecute
        && functions.WaitFlowEventExecute
        && IsResolvedField(functions.FlowCurrentEventIndex) && IsResolvedField(functions.FlowActive)
        && functions.FlowSubsystemSize != 0
        && functions.ShowInfoPopupWindow
        && functions.CreateTransientTexture && functions.RetainObject && functions.ReleaseObject
#endif
        && IsResolvedField(functions.LiveDoorWasOpened) && functions.LiveDoorClassSize != 0
        && IsResolvedField(functions.LiveFinishedSpawnerGuids)
        && IsResolvedField(functions.SpawnerFinishedFlag) && functions.SpawnerFragmentSize != 0
        && IsResolvedField(functions.HandlerSpawners) && IsResolvedField(functions.MassEntityManager)
        && IsResolvedField(functions.SpawnRequests) && IsResolvedField(functions.FoundableOwnership)
        && IsResolvedField(functions.MassEntities)
        && IsResolvedField(functions.ExecutedSpawnerGuids)
#ifdef _DEBUG
        && PluginMap::IsResolved(functions.StorageEmptySize)
        && PluginMap::IsResolved(functions.StorageEmptyOutput)
        && functions.GetWorldTimerManager && functions.FindTimer && functions.ClearTimer
#endif
        ;
}

/** Confirms a scanned native field has a usable address offset and storage size. */
bool NativeApi::IsResolvedField(const ResolvedNativeField& field)
{
    return field.Offset >= 0 && field.Size > 0;
}
}
