/** Initializes and retires Replay's published native bindings. */
#include "NativeApi.h"
#include "plugin.h"
#include "plugin_helpers.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#include "CoreUObject_structs.hpp"
#include "Chimera_parameters.hpp"
#include "AuItems_classes.hpp"
#include "AuActorPlacement_classes.hpp"
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "MassAIPrototypeEnemyRuntime_classes.hpp"
#include "MassActors_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#include <cstddef>
#include <cstring>
#include <iterator>
#include <new>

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
        if (auto* self = GetSelf(); self && self->logger)
        {
            self->logger->Error(self,
                "Replay: native binding initialization rejected because required native resolution, mapping, or ABI readiness is false");
        }
        return false;
    }

    NativeFunctions candidate{};
    BindGameplay(candidate, addresses);
    BindFoundables(candidate, addresses);
    candidate.TeleportSize = addresses.TeleportSize;
    candidate.TeleportLocation = addresses.TeleportLocation;
    candidate.TeleportRotation = addresses.TeleportRotation;
    candidate.TeleportResult = addresses.TeleportResult;
    candidate.StringToNameSize = addresses.StringToNameSize;
    candidate.StringToNameInput = addresses.StringToNameInput;
    candidate.StringToNameOutput = addresses.StringToNameOutput;
    candidate.StringToTextSize = addresses.StringToTextSize;
    candidate.StringToTextInput = addresses.StringToTextInput;
    candidate.StringToTextOutput = addresses.StringToTextOutput;
    candidate.TextToStringSize = addresses.TextToStringSize;
    candidate.TextToStringInput = addresses.TextToStringInput;
    candidate.TextToStringOutput = addresses.TextToStringOutput;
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
        if (auto* self = GetSelf(); self && self->logger)
        {
            self->logger->Error(self,
                "Replay: native binding readiness rejected, see failure only binding and field diagnostics above");
        }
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
    return false;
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

bool NativeApi::ReadForgottenEngineState(SDK::UWorld* world,
    SDK::ECrMegamachineState* state)
{
    if (!_ready || world == nullptr || state == nullptr)
    {
        return false;
    }
    SDK::UCrMegamachinesSubsystem* subsystem = GetMegamachinesSubsystem(world);
    SDK::UFunction* function = subsystem != nullptr && subsystem->Class != nullptr
        ? subsystem->Class->GetFunction("CrMegamachinesSubsystem", "GetMegamachineState")
        : nullptr;
    const auto& fields = _functions.Mapped;
    PluginMap::ParamsBlock parameters = PluginMap::ParamsBlockOf(
        fields.MegamachineGetStateSize,
        { &fields.MegamachineGetStateType, &fields.MegamachineGetStateReturn });
    if (function == nullptr || !parameters)
    {
        return false;
    }
    const SDK::ECrMegamachineType type = SDK::ECrMegamachineType::Forgotten_Engine;
    std::memcpy(parameters.Param("InMegamachineType"), &type, sizeof(type));
    if (!PluginMap::Call(subsystem, function, parameters))
    {
        return false;
    }
    const std::uint8_t* result = parameters.Param("ReturnValue");
    if (result == nullptr)
    {
        return false;
    }
    std::memcpy(state, result, sizeof(*state));
    return true;
}

bool NativeApi::SetForgottenEngineState(SDK::UWorld* world,
    SDK::ECrMegamachineState state)
{
    if (!_ready || world == nullptr)
    {
        return false;
    }
    SDK::UCrMegamachinesSubsystem* subsystem = GetMegamachinesSubsystem(world);
    SDK::UFunction* function = subsystem != nullptr && subsystem->Class != nullptr
        ? subsystem->Class->GetFunction("CrMegamachinesSubsystem", "SetMegamachineState")
        : nullptr;
    const auto& fields = _functions.Mapped;
    PluginMap::ParamsBlock parameters = PluginMap::ParamsBlockOf(
        fields.MegamachineSetStateSize,
        { &fields.MegamachineSetStateType, &fields.MegamachineSetStateValue });
    if (function == nullptr || !parameters)
    {
        return false;
    }
    const SDK::ECrMegamachineType type = SDK::ECrMegamachineType::Forgotten_Engine;
    std::memcpy(parameters.Param("InMegamachineType"), &type, sizeof(type));
    std::memcpy(parameters.Param("InState"), &state, sizeof(state));
    return PluginMap::Call(subsystem, function, parameters);
}

SDK::UCrMegamachinesSubsystem* NativeApi::GetMegamachinesSubsystem(SDK::UWorld* world)
{
    return static_cast<SDK::UCrMegamachinesSubsystem*>(GetWorldSubsystem(world,
        SDK::UCrMegamachinesSubsystem::StaticClass()));
}

/** Invokes the generic reflected subsystem lookup for the supplied world and class. */
SDK::UWorldSubsystem* NativeApi::GetWorldSubsystem(SDK::UWorld* world,
    SDK::UClass* subsystemClassObject)
{
    if (!_ready || world == nullptr || subsystemClassObject == nullptr)
    {
        return nullptr;
    }
    const auto& fields = _functions.Mapped;
    PluginMap::ParamsBlock parameters = PluginMap::ParamsBlockOf(
        fields.GetWorldSubsystemSize,
        { &fields.GetWorldSubsystemContext, &fields.GetWorldSubsystemClass,
            &fields.GetWorldSubsystemReturn });
    auto* context = parameters.Param("ContextObject");
    auto* subsystemClassField = parameters.Param("Class_0");
    auto* returnValue = parameters.Param("ReturnValue");
    SDK::TSubclassOf<SDK::UWorldSubsystem> subsystemClass(subsystemClassObject);
    if (!parameters || context == nullptr || subsystemClassField == nullptr
        || returnValue == nullptr
        || fields.GetWorldSubsystemContext.resolvedSize != sizeof(world)
        || fields.GetWorldSubsystemClass.resolvedSize != sizeof(subsystemClass)
        || fields.GetWorldSubsystemReturn.resolvedSize != sizeof(SDK::UWorldSubsystem*))
    {
        return nullptr;
    }
    std::memcpy(context, &world, sizeof(world));
    std::memcpy(subsystemClassField, &subsystemClass, sizeof(subsystemClass));

    SDK::UClass* libraryClass = SDK::USubsystemBlueprintLibrary::StaticClass();
    SDK::USubsystemBlueprintLibrary* library =
        SDK::USubsystemBlueprintLibrary::GetDefaultObj();
    if (libraryClass == nullptr || library == nullptr)
    {
        return nullptr;
    }
    SDK::UFunction* function = libraryClass->GetFunction(
        "SubsystemBlueprintLibrary", "GetWorldSubsystem");
    if (!PluginMap::Call(library, function, parameters))
    {
        return nullptr;
    }
    SDK::UWorldSubsystem* subsystem = nullptr;
    std::memcpy(&subsystem, returnValue, sizeof(subsystem));
    return subsystem;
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
#ifdef _DEBUG
    candidate.TimelineEventOnPlay = reinterpret_cast<TimelineEventCallback>(
        addresses.TimelineEventOnPlay);
    candidate.TimelineEventOnCompleted = reinterpret_cast<TimelineEventCallback>(
        addresses.TimelineEventOnCompleted);
#endif
    candidate.IsPlayerInForgottenEngine = reinterpret_cast<IsPlayerInForgottenEngineFunction>(addresses.IsPlayerInForgottenEngine);
    candidate.ReadActorNetMode = reinterpret_cast<ReadActorNetModeFunction>(addresses.ReadActorNetMode);
    candidate.GetGameplayTimeSeconds = reinterpret_cast<GetGameplayTimeSecondsFunction>(addresses.GetGameplayTimeSeconds);
    candidate.GetWorldNumPlayerControllers = reinterpret_cast<GetWorldNumPlayerControllersFunction>(
        addresses.GetWorldNumPlayerControllers);
    candidate.GetWorldPlayerControllerIterator = reinterpret_cast<GetWorldPlayerControllerIteratorFunction>(
        addresses.GetWorldPlayerControllerIterator);
    candidate.GetCharacterPlayerSaveData = reinterpret_cast<GetCharacterPlayerSaveDataFunction>(
        addresses.GetCharacterPlayerSaveData);
    candidate.LoadPlayerCharacterData = reinterpret_cast<LoadPlayerCharacterDataFunction>(
        addresses.LoadPlayerCharacterData);
    candidate.PreLoginAsync = reinterpret_cast<PreLoginAsyncFunction>(addresses.PreLoginAsync);
    candidate.NetConnectionCleanUp = reinterpret_cast<NetConnectionCleanUpFunction>(
        addresses.NetConnectionCleanUp);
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
    candidate.SetRadiationLevel = reinterpret_cast<SetRadiationLevelFunction>(
        addresses.SetRadiationLevel);
    candidate.GetMassSaveSubsystem = reinterpret_cast<GetMassSaveSubsystemFunction>(addresses.GetMassSaveSubsystem);
    candidate.SaveInfectionActorRawData = reinterpret_cast<SaveInfectionActorRawDataFunction>(addresses.SaveInfectionActorRawData);
    candidate.ConstructMapHelper = reinterpret_cast<ConstructMapHelperFunction>(addresses.ConstructMapHelper);
    candidate.RemoveMapEntry = reinterpret_cast<RemoveMapEntryFunction>(addresses.RemoveMapEntry);
    candidate.RemoveExecutedGuid = reinterpret_cast<RemoveExecutedGuidFunction>(addresses.RemoveExecutedGuid);
    candidate.FlowExecute = reinterpret_cast<FlowExecuteFunction>(addresses.FlowExecute);
    candidate.FlowDeactivate = reinterpret_cast<FlowDeactivateFunction>(addresses.FlowDeactivate);
    candidate.WaitFlowEventExecute = reinterpret_cast<WaitFlowEventExecuteFunction>(addresses.WaitFlowEventExecute);
#ifdef _DEBUG
    candidate.GetWorldTimerManager = reinterpret_cast<GetWorldTimerManagerFunction>(addresses.GetWorldTimerManager);
    candidate.FindTimer = reinterpret_cast<FindTimerFunction>(addresses.FindTimer);
    candidate.ClearTimer = reinterpret_cast<ClearTimerFunction>(addresses.ClearTimer);
    candidate.SpawnerActivated = addresses.SpawnerActivated;
    candidate.SpawnerTriggersDisabled = addresses.SpawnerTriggersDisabled;
    candidate.SpawnerSpawnData = addresses.SpawnerSpawnData;
#endif
    candidate.LiveDoorWasOpened = addresses.LiveDoorWasOpened;
    candidate.LiveDoorClassSize = addresses.LiveDoorClassSize;
    candidate.LiveFinishedSpawnerGuids = addresses.LiveFinishedSpawnerGuids;
    candidate.SpawnerFinishedFlag = addresses.SpawnerFinishedFlag;
    candidate.SpawnerFragmentSize = addresses.SpawnerFragmentSize;
    candidate.MassActorFragmentSize = addresses.MassActorFragmentSize;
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
    candidate.PopupExecute = reinterpret_cast<PopupExecuteFunction>(addresses.PopupExecute);
    candidate.ShowInfoPopupWindow = reinterpret_cast<ShowInfoPopupWindowFunction>(addresses.ShowInfoPopupWindow);
    candidate.CreateTransientTexture = reinterpret_cast<CreateTransientTextureFunction>(addresses.CreateTransientTexture);
    candidate.RetainObject = reinterpret_cast<RetainObjectFunction>(addresses.RetainObject);
    candidate.ReleaseObject = reinterpret_cast<ReleaseObjectFunction>(addresses.ReleaseObject);
}
#endif

template <typename T>
bool NativeApi::IsMappedFieldLayout(const PluginFieldSpec& field, IPluginSelf* self)
{
    const bool valid = field.offset >= 0 && field.resolvedSize == sizeof(T)
        && field.offset % alignof(T) == 0;
    if (!valid)
    {
        if (self && self->logger)
        {
            self->logger->Error(self,
                "Replay: mapped field ABI rejected key = %s, offset = %d, offsetRemainder = %d, actualSize = %u, expectedSize = %u, alignment = %u",
                field.key, field.offset,
                field.offset % static_cast<std::int32_t>(alignof(T)), field.resolvedSize,
                static_cast<unsigned>(sizeof(T)), static_cast<unsigned>(alignof(T)));
        }
    }
    return valid;
}

bool NativeApi::ValidateMappedFields(const ResolvedAddresses& addresses, IPluginSelf* self)
{
    NativeFunctions fields{};
    fields.Mapped = addresses.Mapped;
    fields.MassActorFragmentSize = addresses.MassActorFragmentSize;
    const bool replayFieldsValid = AreMappedReplayFieldsComplete(fields, self);
    bool worldFieldsValid = true;
    worldFieldsValid = IsMappedFieldLayout<SDK::AGameStateBase*>(addresses.Mapped.WorldGameState, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<SDK::AGameModeBase*>(addresses.Mapped.WorldAuthorityGameMode, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<UC::TArray<SDK::ULevel*>>(addresses.Mapped.WorldLevels, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<UC::TArray<SDK::ULevel*>>(addresses.Mapped.WorldMakingVisibleLevels, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<UC::TArray<SDK::ULevel*>>(addresses.Mapped.WorldMakingInvisibleLevels, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<SDK::UWorld*>(addresses.Mapped.LevelOwningWorld, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<SDK::AGameModeBase*>(addresses.Mapped.BaseGameStateAuthorityGameMode, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<UC::TArray<SDK::APlayerState*>>(addresses.Mapped.BaseGameStatePlayerArray, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<SDK::ENetRole>(addresses.Mapped.ActorRole, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<SDK::USceneComponent*>(addresses.Mapped.ActorRootComponent, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<SDK::APawn*>(addresses.Mapped.ControllerPawn, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<SDK::APlayerState*>(addresses.Mapped.ControllerPlayerState, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<SDK::FTransform>(addresses.Mapped.PlayerSavedWorldTransform, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<UC::TArray<SDK::AActor*>>(addresses.LevelActorsField, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<SDK::EFunctionFlags>(addresses.FunctionFlagsField, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<SDK::FField*>(addresses.ChildPropertiesField, self) && worldFieldsValid;
    worldFieldsValid = IsMappedFieldLayout<std::uint16_t>(addresses.ParmsSizeField, self) && worldFieldsValid;
    if (!replayFieldsValid && self && self->logger)
    {
        self->logger->Error(self, "Replay: mapped ABI validation rejected a Replay gameplay field contract");
    }
    if (!worldFieldsValid && self && self->logger)
    {
        self->logger->Error(self, "Replay: mapped ABI validation rejected a world, level, player, or invocation field contract");
    }
    return replayFieldsValid && worldFieldsValid;
}

bool NativeApi::AreMappedReplayFieldsComplete(const NativeFunctions& functions, IPluginSelf* self)
{
    bool fieldsValid = true;
    const auto& subsystemLookup = functions.Mapped;
    const bool subsystemLookupSize = IsResolvedParameter(subsystemLookup.GetWorldSubsystemSize);
    const bool subsystemLookupContext = IsResolvedParameter(subsystemLookup.GetWorldSubsystemContext);
    const bool subsystemLookupClass = IsResolvedParameter(subsystemLookup.GetWorldSubsystemClass);
    const bool subsystemLookupReturn = IsResolvedParameter(subsystemLookup.GetWorldSubsystemReturn);
    const bool subsystemLookupLayout = subsystemLookupSize && subsystemLookupContext
        && subsystemLookupClass && subsystemLookupReturn
        && subsystemLookup.GetWorldSubsystemContext.resolvedSize == sizeof(SDK::UObject*)
        && subsystemLookup.GetWorldSubsystemClass.resolvedSize
            == sizeof(SDK::TSubclassOf<SDK::UWorldSubsystem>)
        && subsystemLookup.GetWorldSubsystemReturn.resolvedSize == sizeof(SDK::UWorldSubsystem*)
        && static_cast<bool>(PluginMap::ParamsBlockOf(subsystemLookup.GetWorldSubsystemSize,
            { &subsystemLookup.GetWorldSubsystemContext,
                &subsystemLookup.GetWorldSubsystemClass,
                &subsystemLookup.GetWorldSubsystemReturn }));
    if (!subsystemLookupLayout && self != nullptr && self->logger != nullptr)
    {
        self->logger->Error(self,
            "Replay: mapped SubsystemBlueprintLibrary.GetWorldSubsystem parameter contract is incomplete or has an unsupported layout");
    }
    fieldsValid = subsystemLookupLayout && fieldsValid;
    fieldsValid = IsMappedFieldLayout<SDK::ACrForgottenEngineReplicationHelper*>(functions.Mapped.GameStateForgottenEngineHelper, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<SDK::ACrMapMenuDataReplicationHelper*>(functions.Mapped.MapMenuDataReplicationHelper, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::ACrGameStateBase::MegamachineDoors)>(functions.Mapped.MegamachineDoors, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::ACrGameStateBase::MegamachineDevicesCustomData)>(functions.Mapped.MegamachineDevicesCustomData, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::ACrGameStateBase::MegamachineTimelineDevices)>(functions.Mapped.MegamachineTimelineDevices, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::ACrForgottenEngineReplicationHelper::ForgottenEngineState)>(functions.Mapped.ForgottenEngineState, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated)>(functions.Mapped.RadiationLevel, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrRadiationBordersSubsystem::CurrentRadiationLevel)>(
        functions.Mapped.RadiationBordersCurrentLevel, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::ACrMegamachineMainEngine::ItemNeededToUnlock)>(functions.Mapped.ItemNeededToUnlock, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FMegamachineDoorSaveData::State_Inside)>(functions.Mapped.DoorInsideState, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FMegamachineDoorSaveData::State_Outside)>(functions.Mapped.DoorOutsideState, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FMegamachineDoorSaveData::bWasOpened)>(functions.Mapped.DoorSaveWasOpened, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FMegamachineDoorSaveData::bExternalLock)>(functions.Mapped.DoorExternalLock, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FMegamachineDoorSaveData::bWasUnlocked)>(functions.Mapped.DoorUnlocked, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated)>(functions.Mapped.TimelineDeviceActivated, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FMegamachineTimelineDeviceSaveData::State)>(functions.Mapped.TimelineDeviceState, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime)>(functions.Mapped.TimelineDeviceTime, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::ACrTimelineEvent::CurrentState)>(functions.Mapped.TimelineCurrentState, self) && fieldsValid;
#ifdef _DEBUG
    fieldsValid = IsMappedFieldLayout<bool>(
        functions.Mapped.TimelineAllEnemiesMustBeDead, self) && fieldsValid;
#endif
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrFlowSubsystem::CurrentFlow)>(functions.Mapped.FlowCurrent, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrFlowSubsystem::CurrentFlowEvent)>(functions.Mapped.FlowCurrentEvent, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<std::int32_t>(functions.Mapped.FlowCurrentEventIndex, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<bool>(functions.Mapped.FlowActive, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FCrFlowEventCombinedData::FlowEvents)>(functions.Mapped.FlowEvents, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrWaitFlowEvent::Time)>(functions.Mapped.WaitTime, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrWaitFlowEvent::World)>(functions.Mapped.WaitWorld, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrPopupWindowFlowEvent::Image)>(functions.Mapped.PopupImage, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrPopupWindowFlowEvent::Context)>(functions.Mapped.PopupContext, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrPopupWindowFlowEvent::ContextValue)>(functions.Mapped.PopupContextValue, self) && fieldsValid;
    fieldsValid = AreMappedRegenerationFieldsComplete(functions, self) && fieldsValid;
    fieldsValid = AreMappedInventoryFieldsComplete(functions, self) && fieldsValid;
    return fieldsValid;
}

bool NativeApi::AreMappedRegenerationFieldsComplete(const NativeFunctions& functions, IPluginSelf* self)
{
    bool fieldLayoutsValid = true;
    fieldLayoutsValid = IsMappedFieldLayout<decltype(SDK::AAbstractMassEnemySpawner::CreateMassEntityTimer)>(functions.Mapped.SpawnerTimer, self) && fieldLayoutsValid;
    fieldLayoutsValid = IsMappedFieldLayout<decltype(SDK::AAuAPSimpleMassSpawner::Guid)>(functions.Mapped.SimpleSpawnerGuid, self) && fieldLayoutsValid;
    fieldLayoutsValid = IsMappedFieldLayout<decltype(SDK::ACrAISpawner::SpawnerGuid)>(functions.Mapped.AiSpawnerGuid, self) && fieldLayoutsValid;
    fieldLayoutsValid = IsMappedFieldLayout<decltype(SDK::ACrGameStateBase::InfectionActors)>(functions.Mapped.InfectionActors, self) && fieldLayoutsValid;
    fieldLayoutsValid = IsMappedFieldLayout<decltype(SDK::FInfectionActorSaveData::bWasDestroyed)>(functions.Mapped.InfectionDestroyed, self) && fieldLayoutsValid;
    fieldLayoutsValid = IsMappedFieldLayout<decltype(SDK::FCrAISpawnRequestData::SpawnerGuid)>(functions.Mapped.SpawnRequestGuid, self) && fieldLayoutsValid;
    fieldLayoutsValid = IsMappedFieldLayout<decltype(SDK::FCrEntitySpawnData::EntityConfigDataPath)>(functions.Mapped.EntityConfigDataPath, self) && fieldLayoutsValid;
    fieldLayoutsValid = IsMappedFieldLayout<decltype(SDK::FCrMassFoundableFragment::OwningSpawnerGuid)>(functions.Mapped.FoundableSpawnerGuid, self) && fieldLayoutsValid;
    fieldLayoutsValid = IsMappedFieldLayout<decltype(SDK::FCrFoundableEntitySpawnData::OwningSpawnerGuid)>(functions.Mapped.FoundableSpawnDataSpawnerGuid, self) && fieldLayoutsValid;
    fieldLayoutsValid = IsMappedFieldLayout<decltype(SDK::FCrMassPersistentEntityID::ID)>(functions.Mapped.PersistentEntityId, self) && fieldLayoutsValid;
    fieldLayoutsValid = IsMappedFieldLayout<decltype(SDK::FMassActorFragment::Actor)>(functions.Mapped.MassActorFragmentActor, self) && fieldLayoutsValid;
    if (!fieldLayoutsValid)
    {
        return false;
    }
    const auto actorOffset = static_cast<std::uint32_t>(functions.Mapped.MassActorFragmentActor.offset);
    const auto actorSize = functions.Mapped.MassActorFragmentActor.resolvedSize;
    const auto fragmentSize = functions.MassActorFragmentSize;
    const bool actorInBounds = fragmentSize != 0 && actorOffset <= fragmentSize
        && actorSize <= fragmentSize - actorOffset;
    if (!actorInBounds && self && self->logger)
    {
        self->logger->Error(self,
            "Replay: mapped field bounds rejected key = FMassActorFragment::Actor, offset = %u, actualSize = %u, classSize = %u",
            actorOffset, actorSize, fragmentSize);
    }
    return actorInBounds;
}

bool NativeApi::AreMappedInventoryFieldsComplete(const NativeFunctions& functions, IPluginSelf* self)
{
    bool fieldsValid = true;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FCrInventoryFragment::InputInventoryContainer)>(functions.Mapped.InventoryInput, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FCrInventoryFragment::MainInventoryContainer)>(functions.Mapped.InventoryMain, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FCrItemsStorageContainer::Items)>(functions.Mapped.StorageItems, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FCrStorageItem::SlotID)>(functions.Mapped.StorageSlotId, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FCrStorageItem::Item)>(functions.Mapped.StorageItem, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FCrStorageItem::Column)>(functions.Mapped.StorageColumn, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FCrStorageItem::Row)>(functions.Mapped.StorageRow, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FCrStorageItem::OwnerSlot)>(functions.Mapped.StorageOwnerSlot, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FCrStorageItem::ItemTypeFilter)>(functions.Mapped.StorageItemTypeFilter, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FCrStorageItem::bIsDisabled)>(functions.Mapped.StorageDisabled, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FAuSimpleItem::ItemId)>(functions.Mapped.SimpleItemId, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FAuItemId::Handle)>(functions.Mapped.ItemIdHandle, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FAuSimpleItem::ItemDataBase)>(functions.Mapped.SimpleItemDataBase, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::FAuSimpleItem::Count)>(functions.Mapped.SimpleItemCount, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UAuItemDataBase::StackingType)>(functions.Mapped.ItemStackingType, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UAuItemDataBase::MaxStack)>(functions.Mapped.ItemMaxStack, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UAuItemDataBase::UIItemType)>(functions.Mapped.ItemUiType, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrBuildingItemStorageComponent::InventoryType)>(functions.Mapped.InventoryType, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrBuildingItemStorageComponent::MassActorComponent)>(functions.Mapped.BuildingMassActorComponent, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrMassActorComponent::EntityHandle)>(functions.Mapped.MassEntityHandle, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrMassPersistentIDSubsystem::IDHandleMap)>(functions.Mapped.PersistentIdMap, self) && fieldsValid;
    fieldsValid = IsMappedFieldLayout<decltype(SDK::UCrMassPersistentIDSubsystem::HandleIDMap)>(functions.Mapped.PersistentHandleMap, self) && fieldsValid;
    return fieldsValid;
}

/** Checks all common and build-applicable binding groups without short-circuiting diagnostics. */
bool NativeApi::AreNativeFunctionBindingsComplete(const NativeFunctions& functions, IPluginSelf* self)
{
    bool complete = AreGameplayBindingsComplete(functions);
    complete = AreFoundableBindingsComplete(functions) && complete;
    complete = AreSharedBindingsComplete(functions) && complete;
    complete = AreParameterMappingsComplete(functions, self) && complete;
#ifdef MODLOADER_CLIENT_BUILD
    complete = ArePresentationBindingsComplete(functions) && complete;
#endif
    return complete;
}

/** Logs every missing binding in a supplied group and returns whether all are assigned. */
bool NativeApi::CheckNativeBindings(const NativeBindingCheck* bindings, std::size_t count)
{
    bool complete = true;
    for (std::size_t index = 0; index < count; ++index)
    {
        if (!bindings[index].Resolved)
        {
            complete = false;
            if (auto* self = GetSelf(); self && self->logger)
            {
                self->logger->Error(self, "Replay: required native binding missing key = %s", bindings[index].Key);
            }
        }
    }
    return complete;
}

/** Checks common world, player, Mass admission and door functions. */
bool NativeApi::AreGameplayBindingsComplete(const NativeFunctions& functions)
{
    const NativeBindingCheck bindings[]{
        { "ACrCharacterPlayerBase::IsPlayerInForgottenEngine", functions.IsPlayerInForgottenEngine != nullptr },
        { "AActor::InternalGetNetMode", functions.ReadActorNetMode != nullptr },
        { "UGameplayStatics::GetTimeSeconds", functions.GetGameplayTimeSeconds != nullptr },
        { "UWorld::GetNumPlayerControllers", functions.GetWorldNumPlayerControllers != nullptr },
        { "UWorld::GetPlayerControllerIterator", functions.GetWorldPlayerControllerIterator != nullptr },
        { "ACrGameStateBase::GetCharacterPlayerSaveData", functions.GetCharacterPlayerSaveData != nullptr },
        { "ACrCharacterPlayerBase::LoadPlayerCharacterData", functions.LoadPlayerCharacterData != nullptr },
        { "ACrGameModeBase::PreLoginAsync", functions.PreLoginAsync != nullptr },
        { "UNetConnection::CleanUp", functions.NetConnectionCleanUp != nullptr },
        { "UWorld::GetSubsystem<UMassEnemySpawnSubsystem>", functions.GetMassEnemySpawnSubsystem != nullptr },
        { "UWorld::GetSubsystem<UMassEnemyAiHandlerSubsystem>", functions.GetMassEnemyAiHandlerSubsystem != nullptr },
        { "UWorld::GetSubsystem<UCrAISpawnRequestSubsystem>", functions.GetCrAISpawnRequestSubsystem != nullptr },
        { "UWorld::GetSubsystem<UMassEntitySubsystem>", functions.GetMassEntitySubsystem != nullptr },
        { "FMassEntityManager::IsEntityValid", functions.IsMassEntityValid != nullptr },
        { "FMassEntityManager::BatchDestroyEntities", functions.BatchDestroyMassEntities != nullptr },
        { "UMassEnemyAiHandlerSubsystem::GetActiveAiCount", functions.GetSpawnerActiveAiCount != nullptr },
        { "FMassEnemySpawnerFragment::StaticStruct", functions.EnemySpawnerFragmentType != nullptr },
        { "UMassEnemySpawnSubsystem::UnregisterExecutedMassEnemySpawnerGuid", functions.UnregisterExecutedSpawnerGuid != nullptr },
        { "ACrMegamachineDoor::HasRequiredCard", functions.HasRequiredCard != nullptr },
        { "UCrRadiationBordersSubsystem::SetRadiationLevel", functions.SetRadiationLevel != nullptr }
    };
    return CheckNativeBindings(bindings, std::size(bindings));
}

/** Checks the required foundable subsystem, inventory and item functions. */
bool NativeApi::AreFoundableBindingsComplete(const NativeFunctions& functions)
{
    const NativeBindingCheck bindings[]{
        { "UWorld::GetSubsystem<UCrMassSaveSubsystem>", functions.GetMassSaveSubsystem != nullptr },
        { "UWorld::GetSubsystem<UCrMassPersistentIDSubsystem>", functions.FoundableGetIds != nullptr },
        { "UWorld::GetSubsystem<UAuItemDataBaseSubsystem>", functions.FoundableGetItems != nullptr },
        { "FMassEntityManager::IsEntityBuilt", functions.FoundableBuilt != nullptr },
        { "FMassEntityManager::InternalGetFragmentDataPtr", functions.FoundableFragment != nullptr },
        { "FCrInventoryFragment::StaticStruct", functions.FoundableInventoryType != nullptr },
        { "FCrMassFoundableFragment::StaticStruct", functions.FoundableFragmentType != nullptr },
        { "FCrItemsStorageContainer::StaticStruct", functions.FoundableStorageType != nullptr },
        { "UScriptStruct::InitializeStruct", functions.FoundableInitialize != nullptr },
        { "UScriptStruct::CopyScriptStruct", functions.FoundableCopy != nullptr },
        { "UScriptStruct::DestroyStruct", functions.FoundableDestroy != nullptr },
        { "FCrItemsStorageContainer::RemoveItem", functions.FoundableRemove != nullptr },
        { "FCrItemsStorageContainer::MergeOrAddItem", functions.FoundableMerge != nullptr },
        { "FFastArraySerializer::MarkArrayDirty", functions.FoundableDirty != nullptr },
        { "FAuItemId::Generate", functions.FoundableGenerate != nullptr },
        { "UAuItemDataBaseSubsystem::AddItemDataBase", functions.FoundableRegister != nullptr },
        { "FWeakObjectPtr::IsValid", functions.FoundableWeakValid != nullptr }
    };
    return CheckNativeBindings(bindings, std::size(bindings));
}

/** Checks shared flow, persistence and progression functions. */
bool NativeApi::AreSharedBindingsComplete(const NativeFunctions& functions)
{
    const NativeBindingCheck bindings[]{
        { "UCrFlowSubsystem::ExecuteFlow", functions.FlowExecute != nullptr },
        { "UCrFlowSubsystem::Deactivate", functions.FlowDeactivate != nullptr },
        { "UCrWaitFlowEvent::Execute", functions.WaitFlowEventExecute != nullptr },
        { "ACrGameStateBase::SaveInfectionActorRawData", functions.SaveInfectionActorRawData != nullptr },
        { "FScriptMapHelper::FScriptMapHelper", functions.ConstructMapHelper != nullptr },
        { "FScriptMapHelper::RemoveAt", functions.RemoveMapEntry != nullptr },
        { "TSet<FGuid>::Remove", functions.RemoveExecutedGuid != nullptr },
        { "ACrMegamachineMainEngine::OnCompleted", functions.MainEngineCompleted != nullptr }
    };
    const bool sharedBindingsComplete = CheckNativeBindings(bindings, std::size(bindings));
#ifdef _DEBUG
    const NativeBindingCheck debugBindings[]{
        { "ACrTimelineEvent::OnPlay", functions.TimelineEventOnPlay != nullptr },
        { "ACrTimelineEvent::OnCompleted", functions.TimelineEventOnCompleted != nullptr }
    };
    const bool debugBindingsComplete = CheckNativeBindings(debugBindings,
        std::size(debugBindings));
    return sharedBindingsComplete && debugBindingsComplete;
#else
    return sharedBindingsComplete;
#endif
}

/** Resolves the same UFunction that will receive the mapped parameter block. */
SDK::UFunction* NativeApi::ResolveActorTeleport(SDK::AActor* actor)
{
    if (!IsReady() || actor == nullptr || actor->Class == nullptr)
    {
        return nullptr;
    }
    return actor->Class->GetFunction("Actor", "K2_TeleportTo");
}

/** Invokes K2_TeleportTo with loader-resolved parameter locations and bool mask. */
bool NativeApi::InvokeActorTeleport(SDK::AActor* actor, SDK::UFunction* function,
    const SDK::FVector& location, const SDK::FRotator& rotation, bool* result)
{
    if (!IsReady() || actor == nullptr || function == nullptr || result == nullptr)
    {
        return false;
    }

    const auto& fields = Functions();
    PluginMap::ParamsBlock parameters = PluginMap::ParamsBlockOf(fields.TeleportSize,
        { &fields.TeleportLocation, &fields.TeleportRotation, &fields.TeleportResult });
    auto* destination = parameters.Param("DestLocation");
    auto* orientation = parameters.Param("DestRotation");
    auto* output = parameters.Param("ReturnValue");
    if (!parameters || destination == nullptr || orientation == nullptr || output == nullptr
        || fields.TeleportLocation.resolvedSize != sizeof(location)
        || fields.TeleportRotation.resolvedSize != sizeof(rotation)
        || fields.TeleportResult.resolvedSize != sizeof(bool)
        || fields.TeleportResult.boolMask != 0xFF
        || reinterpret_cast<std::uintptr_t>(destination) % alignof(SDK::FVector) != 0
        || reinterpret_cast<std::uintptr_t>(orientation) % alignof(SDK::FRotator) != 0)
    {
        return false;
    }

    ::new (static_cast<void*>(destination)) SDK::FVector(location);
    ::new (static_cast<void*>(orientation)) SDK::FRotator(rotation);
    auto* functionFlags = reinterpret_cast<SDK::EFunctionFlags*>(
        reinterpret_cast<std::uint8_t*>(function) + fields.FunctionFlagsField.offset);
    const auto originalFlags = *functionFlags;
    *functionFlags |= static_cast<SDK::EFunctionFlags>(0x400);
    try
    {
        const bool called = PluginMap::Call(actor, function, parameters);
        *functionFlags = originalFlags;
        if (!called)
        {
            return false;
        }
    }
    catch (...)
    {
        *functionFlags = originalFlags;
        throw;
    }
    *result = (*output & fields.TeleportResult.boolMask) != 0;
    return true;
}

/** Checks required StringToName and reflected invocation mappings and layouts. */
bool NativeApi::AreParameterMappingsComplete(const NativeFunctions& functions, IPluginSelf* self)
{
    const auto& megamachine = functions.Mapped;
    const bool megamachineGetRows = IsResolvedParameter(megamachine.MegamachineGetStateSize)
        && IsResolvedParameter(megamachine.MegamachineGetStateType)
        && IsResolvedParameter(megamachine.MegamachineGetStateReturn);
    const bool megamachineSetRows = IsResolvedParameter(megamachine.MegamachineSetStateSize)
        && IsResolvedParameter(megamachine.MegamachineSetStateType)
        && IsResolvedParameter(megamachine.MegamachineSetStateValue);
    const bool megamachineLayouts = megamachineGetRows && megamachineSetRows
        && megamachine.MegamachineGetStateType.resolvedSize
            == sizeof(SDK::ECrMegamachineType)
        && megamachine.MegamachineGetStateReturn.resolvedSize
            == sizeof(SDK::ECrMegamachineState)
        && megamachine.MegamachineSetStateType.resolvedSize
            == sizeof(SDK::ECrMegamachineType)
        && megamachine.MegamachineSetStateValue.resolvedSize
            == sizeof(SDK::ECrMegamachineState)
        && static_cast<bool>(PluginMap::ParamsBlockOf(
            megamachine.MegamachineGetStateSize,
            { &megamachine.MegamachineGetStateType,
                &megamachine.MegamachineGetStateReturn }))
        && static_cast<bool>(PluginMap::ParamsBlockOf(
            megamachine.MegamachineSetStateSize,
            { &megamachine.MegamachineSetStateType,
                &megamachine.MegamachineSetStateValue }));
    if (!megamachineLayouts && self != nullptr && self->logger != nullptr)
    {
        self->logger->Error(self,
            "Replay: mapped Forgotten Engine state parameter contract is incomplete or has an unsupported layout");
    }
    const bool teleportSize = IsResolvedParameter(functions.TeleportSize);
    const bool teleportLocation = IsResolvedParameter(functions.TeleportLocation);
    const bool teleportRotation = IsResolvedParameter(functions.TeleportRotation);
    const bool teleportResult = IsResolvedParameter(functions.TeleportResult);
    const bool teleportLayout = functions.TeleportLocation.resolvedSize == sizeof(SDK::FVector)
        && functions.TeleportRotation.resolvedSize == sizeof(SDK::FRotator)
        && functions.TeleportResult.resolvedSize == sizeof(bool)
        && functions.TeleportResult.boolMask == 0xFF
        && static_cast<bool>(PluginMap::ParamsBlockOf(functions.TeleportSize,
            { &functions.TeleportLocation, &functions.TeleportRotation, &functions.TeleportResult }));
    if (!teleportLayout && self && self->logger)
    {
        self->logger->Error(self,
            "Replay: K2_TeleportTo mapped layout rejected block = %u, location = %d/%u, rotation = %d/%u, result = %d/%u, mask = 0x%02X",
            functions.TeleportSize.resolvedSize, functions.TeleportLocation.offset,
            functions.TeleportLocation.resolvedSize, functions.TeleportRotation.offset,
            functions.TeleportRotation.resolvedSize, functions.TeleportResult.offset,
            functions.TeleportResult.resolvedSize, functions.TeleportResult.boolMask);
    }
    const bool nameSize = IsResolvedParameter(functions.StringToNameSize);
    const bool nameInput = IsResolvedParameter(functions.StringToNameInput);
    const bool nameOutput = IsResolvedParameter(functions.StringToNameOutput);
    const bool levelActors = IsMappedFieldLayout<UC::TArray<SDK::AActor*>>(functions.LevelActorsField, self);
    const bool functionFlags = IsMappedFieldLayout<SDK::EFunctionFlags>(functions.FunctionFlagsField, self);
    const bool childProperties = IsMappedFieldLayout<SDK::FField*>(functions.ChildPropertiesField, self);
    const bool parameterSize = IsMappedFieldLayout<std::uint16_t>(functions.ParmsSizeField, self);
    return teleportSize && teleportLocation && teleportRotation && teleportResult && teleportLayout
        && nameSize && nameInput && nameOutput && levelActors && functionFlags
        && childProperties && parameterSize && megamachineLayouts;
}

#ifdef MODLOADER_CLIENT_BUILD
/** Checks Client presentation addresses and its required StringToText mappings. */
bool NativeApi::ArePresentationBindingsComplete(const NativeFunctions& functions)
{
    const NativeBindingCheck bindings[]{
        { "UCrPopupWindowFlowEvent::Execute", functions.PopupExecute != nullptr },
        { "ACrPlayerControllerBase::ShowInfoPopupWindow", functions.ShowInfoPopupWindow != nullptr },
        { "UTexture2D::CreateTransient", functions.CreateTransientTexture != nullptr },
        { "UObject::AddRef", functions.RetainObject != nullptr },
        { "UEStrongObjectPtr_Private::ReleaseUObject", functions.ReleaseObject != nullptr }
    };
    const bool resolved = CheckNativeBindings(bindings, std::size(bindings));
    const bool textSize = IsResolvedParameter(functions.StringToTextSize);
    const bool textInput = IsResolvedParameter(functions.StringToTextInput);
    const bool textOutput = IsResolvedParameter(functions.StringToTextOutput);
    const bool conversionSize = IsResolvedParameter(functions.TextToStringSize);
    const bool conversionInput = IsResolvedParameter(functions.TextToStringInput);
    const bool conversionOutput = IsResolvedParameter(functions.TextToStringOutput);
    return resolved && textSize && textInput && textOutput
        && conversionSize && conversionInput && conversionOutput;
}
#endif

/** Logs an unresolved required parameter mapping with its current offset and size. */
bool NativeApi::IsResolvedParameter(const PluginFieldSpec& field)
{
    const bool resolved = PluginMap::IsResolved(field);
    if (!resolved)
    {
        if (auto* self = GetSelf(); self && self->logger)
        {
            self->logger->Error(self,
                "Replay: required parameter mapping unresolved key = %s, offset = %d, size = %u",
                field.key, field.offset, field.resolvedSize);
        }
    }
    return resolved;
}

/** Confirms every generally required binding and the applicable presentation bindings. */
bool NativeApi::IsCompleteNativeFunctions(const NativeFunctions& functions)
{
    bool complete = AreNativeFunctionBindingsComplete(functions, GetSelf());
    complete = IsResolvedField(functions.LiveDoorWasOpened, "ACrMegamachineDoor::bWasOpened") && complete;
    if (functions.LiveDoorClassSize == 0)
    {
        complete = false;
        if (auto* self = GetSelf(); self && self->logger)
        {
            self->logger->Error(self, "Replay: native class size validation failed key = ACrMegamachineDoor, actualSize = 0");
        }
    }
    complete = AreMappedReplayFieldsComplete(functions, GetSelf()) && complete;
    complete = IsResolvedField(functions.LiveFinishedSpawnerGuids, "UMassEnemySpawnSubsystem::FinishedSpawnerGuids") && complete;
    complete = IsResolvedField(functions.SpawnerFinishedFlag, "FMassEnemySpawnerFragment::bIsSavedAsFinished") && complete;
    if (functions.SpawnerFragmentSize == 0)
    {
        complete = false;
        if (auto* self = GetSelf(); self && self->logger)
        {
            self->logger->Error(self, "Replay: native class size validation failed key = FMassEnemySpawnerFragment, actualSize = 0");
        }
    }
    if (functions.MassActorFragmentSize == 0)
    {
        complete = false;
        if (auto* self = GetSelf(); self && self->logger)
        {
            self->logger->Error(self, "Replay: native class size validation failed key = FMassActorFragment, actualSize = 0");
        }
    }
    complete = IsResolvedField(functions.HandlerSpawners, "UMassEnemyAiHandlerSubsystem::Spawners") && complete;
    complete = IsResolvedField(functions.MassEntityManager, "UMassEntitySubsystem::EntityManager") && complete;
    complete = IsResolvedField(functions.SpawnRequests, "UCrAISpawnRequestSubsystem::Requests") && complete;
    complete = IsResolvedField(functions.FoundableOwnership, "UCrMassSaveSubsystem::FoundableEntitiesSpawnData") && complete;
    complete = IsResolvedField(functions.MassEntities, "UCrMassSaveSubsystem::EntitiesSpawnData") && complete;
    complete = IsResolvedField(functions.ExecutedSpawnerGuids, "UCrMassSaveSubsystem::ExecutedSpawnersGuids") && complete;
#ifdef _DEBUG
    const bool storageSize = IsResolvedParameter(functions.StorageEmptySize);
    const bool storageOutput = IsResolvedParameter(functions.StorageEmptyOutput);
    const NativeBindingCheck timerBindings[]{
        { "UWorld::GetTimerManager", functions.GetWorldTimerManager != nullptr },
        { "FTimerManager::FindTimer", functions.FindTimer != nullptr },
        { "FTimerManager::InternalClearTimer", functions.ClearTimer != nullptr }
    };
    if (!storageSize || !storageOutput || !CheckNativeBindings(timerBindings, std::size(timerBindings)))
    {
        complete = false;
    }
#endif
    return complete;
}

/** Confirms a scanned native field has a usable address offset and storage size. */
bool NativeApi::IsResolvedField(const ResolvedNativeField& field, const char* key)
{
    const bool resolved = field.Offset >= 0 && field.Size > 0;
    if (!resolved)
    {
        if (auto* self = GetSelf(); self && self->logger)
        {
            self->logger->Error(self,
                "Replay: required native field binding invalid key = %s, offset = %d, size = %u",
                key, field.Offset, field.Size);
        }
    }
    return resolved;
}

}
