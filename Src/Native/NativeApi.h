/** Publishes Replay's typed native ABI and resolved field layouts to runtime consumers. */
#pragma once

#include "Fingerprints.h"

struct IPluginEngineEvents;

namespace UC
{
    class FString;
}

namespace SDK
{
    enum class ECrMegamachineState : std::uint8_t;
    enum class EPixelFormat : std::uint8_t;
    class AActor;
    class ACrCharacterPlayerBase;
    class ACrGameModeBase;
    class ACrGameStateBase;
    class ACrMegamachineDoor;
    class ACrMegamachineMainEngine;
    class ACrTimelineEvent;
    class ACrPlayerControllerBase;
    struct FAuItemId;
    struct FAuSimpleItem;
    struct FCrCharacterPlayerBaseSaveDataPerPlayer;
    struct FCrItemsStorageContainer;
    struct FCrStorageItem;
    struct FFastArraySerializer;
    struct FGuid;
    struct FInfectionActorSaveData;
    struct FMassEntityHandle;
    struct FVector;
    struct FRotator;
    class FName;
    class FText;
    struct FTimerHandle;
    class FWeakObjectPtr;
    class UAuItemDataBase;
    class UAuItemDataBaseSubsystem;
    class UClass;
    class UFunction;
    class UCrAISpawnRequestSubsystem;
    class UCrFlowSubsystem;
    class UCrMassPersistentIDSubsystem;
    class UCrMassSaveSubsystem;
    class UCrPopupWindowFlowEvent;
    class UCrWaitFlowEvent;
    class UMassEnemyAiHandlerSubsystem;
    class UMassEnemySpawnSubsystem;
    class UCrMegamachinesSubsystem;
    class UCrRadiationBordersSubsystem;
    class UMassEntitySubsystem;
    class UObject;
    class UPackage;
    class UScriptStruct;
    class UTexture2D;
    class UNetConnection;
    class UWorldSubsystem;
    class UWorld;
    struct FUniqueNetIdRepl;
    template <typename Signature> class TDelegate;
}

namespace Replay
{
/** Owns the typed shared native ABI until presentation and gameplay have retired. */
class NativeApi final
{
public:
    /** Publishes the complete binding table required by this build configuration. */
    static bool Initialize(const ResolvedAddresses& addresses);

    /** Validates every resolved field layout before a target may register as migrated. */
    static bool ValidateMappedFields(const ResolvedAddresses& addresses, IPluginSelf* self);

    /** True after the required bindings for this build have been published. */
    static bool IsReady();

    /** Clears native bindings after their runtime consumers have retired. */
    static void Shutdown() noexcept;

    /** Describes the three authored Blueprint parameter shapes that Replay invokes. */
    enum class BlueprintInputLayout
    {
        NoParameters,
        NativeBoolean
    };

    /** Verifies an already resolved resident function without searching for objects or classes. */
    static bool VerifyBlueprintInput(const SDK::UFunction* function, BlueprintInputLayout layout);

    /** Resolves the accepted late Blueprint visibility parameter rows on the game thread. */
    static bool ResolveFoundableVisibilityParameters(IPluginSelf* self);

    /** Matches the native by-value TConstArrayView64 passed to texture creation. */
    struct NativeByteView64
    {
        const std::uint8_t* Data;
        std::int64_t Num;
    };

    using IsPlayerInForgottenEngineFunction = bool(__fastcall*)(const SDK::ACrCharacterPlayerBase*);
    using ReadActorNetModeFunction = std::int32_t(__fastcall*)(const SDK::AActor*);
    using GetGameplayTimeSecondsFunction = double(__fastcall*)(const SDK::UObject*);
    using GetWorldNumPlayerControllersFunction = std::int32_t(__fastcall*)(const SDK::UWorld*);
    using GetCharacterPlayerSaveDataFunction = bool(__fastcall*)(SDK::ACrGameStateBase*,
        SDK::ACrCharacterPlayerBase*, SDK::FCrCharacterPlayerBaseSaveDataPerPlayer&);
    using LoadPlayerCharacterDataFunction = void(__fastcall*)(
        SDK::ACrCharacterPlayerBase*, bool&, bool&);
    using PreLoginAsyncFunction = void(__fastcall*)(SDK::ACrGameModeBase*,
        const UC::FString&, const UC::FString&, const SDK::FUniqueNetIdRepl&,
        const SDK::TDelegate<void(const UC::FString&)>&);
    using NetConnectionCleanUpFunction = void(__fastcall*)(SDK::UNetConnection*);

    /** Matches the native by-value world iterator's verified array pointer and index fields. */
    struct WorldPlayerControllerIterator
    {
        const void* ControllerArray = nullptr;
        std::int32_t Index = 0;
        std::int32_t Padding = 0;
    };

    using GetWorldPlayerControllerIteratorFunction = WorldPlayerControllerIterator*(__fastcall*)(
        const SDK::UWorld*, WorldPlayerControllerIterator*);
    using GetMassEnemySpawnSubsystemFunction = SDK::UMassEnemySpawnSubsystem*(__fastcall*)(SDK::UWorld*);
    using GetMassEnemyAiHandlerSubsystemFunction = SDK::UMassEnemyAiHandlerSubsystem*(__fastcall*)(SDK::UWorld*);
    using GetCrAISpawnRequestSubsystemFunction = SDK::UCrAISpawnRequestSubsystem*(__fastcall*)(SDK::UWorld*);
    using GetMassEntitySubsystemFunction = SDK::UMassEntitySubsystem*(__fastcall*)(SDK::UWorld*);
    using IsMassEntityValidFunction = bool(__fastcall*)(const void*, SDK::FMassEntityHandle);
    /** Matches the native by-value TArrayView with a 32-bit count. */
    struct NativeEntityHandleView
    {
        const SDK::FMassEntityHandle* Data;
        std::int32_t Num;
        std::int32_t Padding = 0;
    };
    using BatchDestroyMassEntitiesFunction = void(__fastcall*)(void*, NativeEntityHandleView);
    using GetSpawnerActiveAiCountFunction = std::int32_t(__fastcall*)(
        SDK::UMassEnemyAiHandlerSubsystem*, const SDK::FGuid&);
    using EnemySpawnerFragmentTypeFunction = SDK::UScriptStruct*(__fastcall*)();
    using UnregisterExecutedSpawnerGuidFunction = bool(__fastcall*)(SDK::UMassEnemySpawnSubsystem*, SDK::FGuid);
    using HasRequiredCardFunction = bool(__fastcall*)(SDK::ACrMegamachineDoor*);
    using SetRadiationLevelFunction = void(__fastcall*)(
        SDK::UCrRadiationBordersSubsystem*, std::int32_t);
    using GetMassSaveSubsystemFunction = SDK::UCrMassSaveSubsystem*(__fastcall*)(const SDK::UWorld*);
    using FoundableGetIdsFunction = SDK::UCrMassPersistentIDSubsystem*(__fastcall*)(const SDK::UWorld*);
    using FoundableGetItemsFunction = SDK::UAuItemDataBaseSubsystem*(__fastcall*)(const SDK::UWorld*);
    using FoundableBuiltFunction = bool(__fastcall*)(const void*, SDK::FMassEntityHandle);
    using FoundableFragmentFunction = void*(__fastcall*)(const void*, SDK::FMassEntityHandle, const SDK::UScriptStruct*);
    using FoundableInventoryTypeFunction = SDK::UScriptStruct*(__fastcall*)();
    using FoundableFragmentTypeFunction = SDK::UScriptStruct*(__fastcall*)();
    using FoundableStorageTypeFunction = SDK::UScriptStruct*(__fastcall*)();
    using FoundableInitializeFunction = void(__fastcall*)(const SDK::UScriptStruct*, void*, std::int32_t);
    using FoundableCopyFunction = void(__fastcall*)(const SDK::UScriptStruct*, void*, const void*, std::int32_t);
    using FoundableDestroyFunction = void(__fastcall*)(const SDK::UScriptStruct*, void*, std::int32_t);
    using FoundableRemoveFunction = void(__fastcall*)(SDK::FCrItemsStorageContainer*, SDK::FAuItemId, std::int32_t);
    using FoundableMergeFunction = std::int32_t(__fastcall*)(SDK::FCrItemsStorageContainer*, SDK::FAuSimpleItem, bool);
    using FoundableDirtyFunction = void(__fastcall*)(SDK::FFastArraySerializer*);
    using FoundableGenerateFunction = SDK::FAuItemId(__fastcall*)();
    using FoundableRegisterFunction = void(__fastcall*)(SDK::UAuItemDataBaseSubsystem*, const SDK::UAuItemDataBase*);
    using FoundableWeakValidFunction = bool(__fastcall*)(const SDK::FWeakObjectPtr*);
    using SaveInfectionActorRawDataFunction = void(__fastcall*)(SDK::ACrGameStateBase*, SDK::FGuid, SDK::FInfectionActorSaveData);
    using ConstructMapHelperFunction = void(__fastcall*)(void*, const void*, const void*);
    using RemoveMapEntryFunction = void(__fastcall*)(void*, std::int32_t, std::int32_t);
    using RemoveExecutedGuidFunction = std::int32_t(__fastcall*)(void*, const SDK::FGuid&);
    using MainEngineCompletedFunction = void(__fastcall*)(SDK::ACrMegamachineMainEngine*);
    using FlowExecuteFunction = void(__fastcall*)(SDK::UCrFlowSubsystem*, const UC::FString&);
    using FlowDeactivateFunction = void(__fastcall*)(SDK::UCrFlowSubsystem*);
    using PopupExecuteFunction = void(__fastcall*)(SDK::UCrPopupWindowFlowEvent*, SDK::UWorld*, bool);
    using WaitFlowEventExecuteFunction = void(__fastcall*)(SDK::UCrWaitFlowEvent*, SDK::UWorld*, bool);
    using ShowInfoPopupWindowFunction = void(__fastcall*)(SDK::ACrPlayerControllerBase*,
        SDK::UTexture2D*, SDK::FText*, SDK::FText*, void*);
    using CreateTransientTextureFunction = SDK::UTexture2D*(__fastcall*)(std::int32_t, std::int32_t,
        SDK::EPixelFormat, SDK::FName, NativeByteView64);
    using RetainObjectFunction = void(__fastcall*)(SDK::UObject*);
    using ReleaseObjectFunction = void(__fastcall*)(SDK::UObject*);
#ifdef _DEBUG
    using TimelineEventCallback = void(__fastcall*)(SDK::ACrTimelineEvent*);
    using GetWorldTimerManagerFunction = void*(__fastcall*)(const SDK::UWorld*);
    using FindTimerFunction = void*(__fastcall*)(void*, const SDK::FTimerHandle&);
    using ClearTimerFunction = void(__fastcall*)(void*, SDK::FTimerHandle);
#endif

    /** Read-only view of the native functions and layouts published at initialization. */
    struct NativeFunctions
    {
        IsPlayerInForgottenEngineFunction IsPlayerInForgottenEngine = nullptr;
        ReadActorNetModeFunction ReadActorNetMode = nullptr;
        GetGameplayTimeSecondsFunction GetGameplayTimeSeconds = nullptr;
        GetWorldNumPlayerControllersFunction GetWorldNumPlayerControllers = nullptr;
        GetWorldPlayerControllerIteratorFunction GetWorldPlayerControllerIterator = nullptr;
        GetCharacterPlayerSaveDataFunction GetCharacterPlayerSaveData = nullptr;
        LoadPlayerCharacterDataFunction LoadPlayerCharacterData = nullptr;
        PreLoginAsyncFunction PreLoginAsync = nullptr;
        NetConnectionCleanUpFunction NetConnectionCleanUp = nullptr;
        GetMassEnemySpawnSubsystemFunction GetMassEnemySpawnSubsystem = nullptr;
        GetMassEnemyAiHandlerSubsystemFunction GetMassEnemyAiHandlerSubsystem = nullptr;
        GetCrAISpawnRequestSubsystemFunction GetCrAISpawnRequestSubsystem = nullptr;
        GetMassEntitySubsystemFunction GetMassEntitySubsystem = nullptr;
        IsMassEntityValidFunction IsMassEntityValid = nullptr;
        BatchDestroyMassEntitiesFunction BatchDestroyMassEntities = nullptr;
        GetSpawnerActiveAiCountFunction GetSpawnerActiveAiCount = nullptr;
        EnemySpawnerFragmentTypeFunction EnemySpawnerFragmentType = nullptr;
        UnregisterExecutedSpawnerGuidFunction UnregisterExecutedSpawnerGuid = nullptr;
        HasRequiredCardFunction HasRequiredCard = nullptr;
        SetRadiationLevelFunction SetRadiationLevel = nullptr;
        GetMassSaveSubsystemFunction GetMassSaveSubsystem = nullptr;
        FoundableGetIdsFunction FoundableGetIds = nullptr;
        FoundableGetItemsFunction FoundableGetItems = nullptr;
        FoundableBuiltFunction FoundableBuilt = nullptr;
        FoundableFragmentFunction FoundableFragment = nullptr;
        FoundableInventoryTypeFunction FoundableInventoryType = nullptr;
        FoundableFragmentTypeFunction FoundableFragmentType = nullptr;
        FoundableStorageTypeFunction FoundableStorageType = nullptr;
        FoundableInitializeFunction FoundableInitialize = nullptr;
        FoundableCopyFunction FoundableCopy = nullptr;
        FoundableDestroyFunction FoundableDestroy = nullptr;
        FoundableRemoveFunction FoundableRemove = nullptr;
        FoundableMergeFunction FoundableMerge = nullptr;
        FoundableDirtyFunction FoundableDirty = nullptr;
        FoundableGenerateFunction FoundableGenerate = nullptr;
        FoundableRegisterFunction FoundableRegister = nullptr;
        FoundableWeakValidFunction FoundableWeakValid = nullptr;
        SaveInfectionActorRawDataFunction SaveInfectionActorRawData = nullptr;
        ConstructMapHelperFunction ConstructMapHelper = nullptr;
        RemoveMapEntryFunction RemoveMapEntry = nullptr;
        RemoveExecutedGuidFunction RemoveExecutedGuid = nullptr;
        MainEngineCompletedFunction MainEngineCompleted = nullptr;
        FlowExecuteFunction FlowExecute = nullptr;
        FlowDeactivateFunction FlowDeactivate = nullptr;
        PopupExecuteFunction PopupExecute = nullptr;
        WaitFlowEventExecuteFunction WaitFlowEventExecute = nullptr;
        ShowInfoPopupWindowFunction ShowInfoPopupWindow = nullptr;
        CreateTransientTextureFunction CreateTransientTexture = nullptr;
        RetainObjectFunction RetainObject = nullptr;
        ReleaseObjectFunction ReleaseObject = nullptr;
#ifdef _DEBUG
        TimelineEventCallback TimelineEventOnPlay = nullptr;
        TimelineEventCallback TimelineEventOnCompleted = nullptr;
        GetWorldTimerManagerFunction GetWorldTimerManager = nullptr;
        FindTimerFunction FindTimer = nullptr;
        ClearTimerFunction ClearTimer = nullptr;
        ResolvedNativeField SpawnerActivated;
        ResolvedNativeField SpawnerTriggersDisabled;
        ResolvedNativeField SpawnerSpawnData;
#endif

        ResolvedNativeField LiveDoorWasOpened;
        std::uint32_t LiveDoorClassSize = 0;
        ResolvedNativeField LiveFinishedSpawnerGuids;
        ResolvedNativeField SpawnerFinishedFlag;
        std::uint32_t SpawnerFragmentSize = 0;
        std::uint32_t MassActorFragmentSize = 0;
        ResolvedNativeField HandlerSpawners;
        ResolvedNativeField MassEntityManager;
        ResolvedNativeField SpawnRequests;
        ResolvedNativeField FoundableOwnership;
        ResolvedNativeField MassEntities;
        ResolvedNativeField ExecutedSpawnerGuids;
        PluginFieldSpec TeleportSize;
        PluginFieldSpec TeleportLocation;
        PluginFieldSpec TeleportRotation;
        PluginFieldSpec TeleportResult;
        PluginFieldSpec StringToNameSize;
        PluginFieldSpec StringToNameInput;
        PluginFieldSpec StringToNameOutput;
        PluginFieldSpec StringToTextSize;
        PluginFieldSpec StringToTextInput;
        PluginFieldSpec StringToTextOutput;
        PluginFieldSpec TextToStringSize;
        PluginFieldSpec TextToStringInput;
        PluginFieldSpec TextToStringOutput;
#ifdef _DEBUG
        PluginFieldSpec StorageEmptySize;
        PluginFieldSpec StorageEmptyOutput;
#endif
        PluginFieldSpec FoundableVisibilitySize;
        PluginFieldSpec FoundableVisibilityInput;
        PluginField<UC::TArray<SDK::AActor*>> LevelActorsField;
        PluginFieldSpec FunctionFlagsField;
        PluginFieldSpec ChildPropertiesField;
        PluginFieldSpec ParmsSizeField;
        MappedReplayFields Mapped;
    };

    /** Loader-provided asset lookup functions acquired at the existing preparation boundary. */
    struct AssetLookupFunctions
    {
        using FindObject = SDK::UObject*(__fastcall*)(SDK::UClass*, SDK::UObject*, const wchar_t*, bool);
        using FindPackage = SDK::UPackage*(__fastcall*)(SDK::UObject*, const wchar_t*);
        using LoadPackage = SDK::UPackage*(__fastcall*)(SDK::UPackage*, const wchar_t*, std::uint32_t, void*, const void*);
        using FullyLoad = void(__fastcall*)(SDK::UPackage*);

        FindObject FindObjectByName = nullptr;
        FindPackage FindPackageByName = nullptr;
        LoadPackage LoadItemPackage = nullptr;
        FullyLoad FullyLoadPackage = nullptr;
    };

    /** Borrows the current function table while Replay's native API is active. */
    static const NativeFunctions& Functions();

    /** Reads Forgotten Engine progression through the authoritative world's native subsystem. */
    static bool ReadForgottenEngineState(SDK::UWorld* world,
        SDK::ECrMegamachineState* state);

    /** Publishes Forgotten Engine progression through the native subsystem notification path. */
    static bool SetForgottenEngineState(SDK::UWorld* world,
        SDK::ECrMegamachineState state);

    /** Resolves a world subsystem through the validated reflected lookup contract. */
    static SDK::UWorldSubsystem* GetWorldSubsystem(SDK::UWorld* world,
        SDK::UClass* subsystemClassObject);

    /** Resolves the actor's reflected teleport function using the published mapping. */
    static SDK::UFunction* ResolveActorTeleport(SDK::AActor* actor);

    /** Invokes the resolved function and returns its native boolean result separately. */
    static bool InvokeActorTeleport(SDK::AActor* actor, SDK::UFunction* function,
        const SDK::FVector& location, const SDK::FRotator& rotation, bool* result);

    /** Acquires the loader's targeted lookup functions at foundable preparation time. */
    static bool BindAssetLookup(const IPluginEngineEvents& engine);

    /** Borrows the loader-provided lookup table after successful acquisition. */
    static const AssetLookupFunctions& AssetLookup();

private:
    /** Identifies one required function binding and its current assignment state. */
    struct NativeBindingCheck
    {
        const char* Key;
        bool Resolved;
    };

    /** Converts required gameplay and Debug functions from the validated scan contract. */
    static void BindGameplay(NativeFunctions& candidate, const ResolvedAddresses& addresses);

    /** Converts the foundable functions and private field layouts from the scan contract. */
    static void BindFoundables(NativeFunctions& candidate, const ResolvedAddresses& addresses);

#ifdef MODLOADER_CLIENT_BUILD
    /** Converts required completion presentation addresses. */
    static void BindPresentation(NativeFunctions& candidate, const ResolvedAddresses& addresses);
#endif

    /** Rejects a candidate table missing any capability required by this build. */
    static bool IsCompleteNativeFunctions(const NativeFunctions& functions);

    /** Checks required gameplay, reflected-layout and applicable Client bindings. */
    static bool AreNativeFunctionBindingsComplete(const NativeFunctions& functions, IPluginSelf* self);

    /** Logs every missing function in one required native binding group. */
    static bool CheckNativeBindings(const NativeBindingCheck* bindings, std::size_t count);

    /** Checks the common gameplay and Mass admission functions. */
    static bool AreGameplayBindingsComplete(const NativeFunctions& functions);

    /** Checks the foundable inventory and item functions. */
    static bool AreFoundableBindingsComplete(const NativeFunctions& functions);

    /** Checks shared flow, persistence and progression functions. */
    static bool AreSharedBindingsComplete(const NativeFunctions& functions);

    /** Checks the native parameter mapping contracts required at startup. */
    static bool AreParameterMappingsComplete(const NativeFunctions& functions, IPluginSelf* self);

#ifdef MODLOADER_CLIENT_BUILD
    /** Checks the presentation bindings required by Client startup. */
    static bool ArePresentationBindingsComplete(const NativeFunctions& functions);
#endif

    /** Reports one unresolved reflected parameter field with its live layout values. */
    static bool IsResolvedParameter(const PluginFieldSpec& field);

    /** Checks mapped FE1 progression, finale and completion-flow layouts. */
    static bool AreMappedReplayFieldsComplete(const NativeFunctions& functions, IPluginSelf* self);

    /** Checks mapped spawner, infection, and saved-Mass member layouts. */
    static bool AreMappedRegenerationFieldsComplete(const NativeFunctions& functions, IPluginSelf* self);

    /** Checks mapped inventory, storage-item, and item-data layouts. */
    static bool AreMappedInventoryFieldsComplete(const NativeFunctions& functions, IPluginSelf* self);

    /** Resolves the native megamachine subsystem from its supplied authoritative world. */
    static SDK::UCrMegamachinesSubsystem* GetMegamachinesSubsystem(SDK::UWorld* world);

    /** Checks whether one native field has a resolved offset and nonzero layout size. */
    static bool IsResolvedField(const ResolvedNativeField& field, const char* key);

    /** Checks one mapped member against its native storage size and alignment. */
    template <typename T>
    static bool IsMappedFieldLayout(const PluginFieldSpec& field, IPluginSelf* self);

    static NativeFunctions _functions;
    static AssetLookupFunctions _assets;
    static bool _ready;
};
}
