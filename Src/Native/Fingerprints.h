/** Declares Replay's callback-scoped native scanner and the value-only scan handoff. */
#pragma once

#include <cstddef>
#include <cstdint>

#include "plugin_interface.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "CoreUObject_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace UC { template <class T> class TArray; }
namespace SDK
{
    class AActor;
    class AGameModeBase;
    class AGameStateBase;
    class AController;
    class APawn;
    class APlayerState;
    class USceneComponent;
    class ULevel;
    class UWorld;
    class UEngine;
    class UMassSignalSubsystem;
    enum class ENetRole : std::uint8_t;
}

#include "plugin_map.h"

struct IPluginSelf;
struct IPluginHookScanner;
struct PluginFieldCandidate;

namespace Replay
{
/** Carries the offset and storage size returned for one native member. */
struct ResolvedNativeField
{
    std::int32_t Offset = -1;
    std::uint32_t Size = 0;
};

/** Carries the one loader-resolved SDK field contract for each existing game member consumer. */
struct MappedReplayFields
{
    PluginField<void> SpawnerTimer;
    PluginField<void> SimpleSpawnerGuid;
    PluginField<void> AiSpawnerGuid;
    PluginField<void> ForgottenEngineState;
    PluginField<void> GameStateForgottenEngineHelper;
    PluginField<void> InfectionActors;
    PluginField<void> MapMenuDataReplicationHelper;
    PluginField<void> MegamachineDoors;
    PluginField<void> MegamachineDevicesCustomData;
    PluginField<void> MegamachineTimelineDevices;
    PluginField<void> RadiationLevel;
    PluginField<std::int32_t> RadiationBordersCurrentLevel;
    PluginField<void> ItemNeededToUnlock;
    PluginField<void> TimelineCurrentState;
#ifdef _DEBUG
    PluginField<bool> TimelineAllEnemiesMustBeDead;
#endif
    PluginField<void> SimpleItemCount;
    PluginField<void> SimpleItemDataBase;
    PluginField<void> SimpleItemId;
    PluginField<void> PlayerSavedWorldTransform;
    PluginField<void> ItemIdHandle;
    PluginField<void> SpawnRequestGuid;
    PluginField<void> EntityConfigDataPath;
    PluginField<void> FlowEvents;
    PluginField<void> InventoryInput;
    PluginField<void> InventoryMain;
    PluginField<void> StorageItems;
    PluginField<void> FoundableSpawnerGuid;
    PluginField<void> FoundableSpawnDataSpawnerGuid;
    PluginField<void> PersistentEntityId;
    PluginField<void> StorageItem;
    PluginField<void> StorageItemTypeFilter;
    PluginField<void> StorageOwnerSlot;
    PluginField<void> StorageSlotId;
    PluginField<void> StorageColumn;
    PluginField<void> StorageRow;
    PluginField<void> StorageDisabled;
    PluginField<void> InfectionDestroyed;
    PluginField<void> DoorInsideState;
    PluginField<void> DoorOutsideState;
    PluginField<void> DoorExternalLock;
    PluginField<void> DoorSaveWasOpened;
    PluginField<void> DoorUnlocked;
    PluginField<void> TimelineDeviceTime;
    PluginField<void> TimelineDeviceState;
    PluginField<void> TimelineDeviceActivated;
    PluginField<void> MegamachineGetStateSize;
    PluginField<void> MegamachineGetStateType;
    PluginField<void> MegamachineGetStateReturn;
    PluginField<void> MegamachineSetStateSize;
    PluginField<void> MegamachineSetStateType;
    PluginField<void> MegamachineSetStateValue;
    PluginField<void> ItemMaxStack;
    PluginField<void> ItemStackingType;
    PluginField<void> ItemUiType;
    PluginField<void> FlowCurrent;
    PluginField<void> FlowCurrentEvent;
    PluginField<void> FlowCurrentEventIndex;
    PluginField<void> FlowActive;
    PluginField<void> MassEntityHandle;
    PluginField<void> PersistentHandleMap;
    PluginField<void> PersistentIdMap;
    PluginField<void> PopupContext;
    PluginField<void> PopupContextValue;
    PluginField<void> PopupImage;
    PluginField<void> WaitTime;
    PluginField<void> WaitWorld;
    PluginField<void> MassActorFragmentActor;
    PluginField<void> InventoryType;
    PluginField<void> BuildingMassActorComponent;
    PluginField<void> DoorLiveWasOpened;
    PluginField<SDK::AGameStateBase*> WorldGameState;
    PluginField<void> LevelActors;
    PluginField<void> FunctionFlags;
    PluginField<void> ChildProperties;
    PluginField<void> ParmsSize;
    PluginFieldSpec GetWorldSubsystemSize;
    PluginFieldSpec GetWorldSubsystemContext;
    PluginFieldSpec GetWorldSubsystemClass;
    PluginFieldSpec GetWorldSubsystemReturn;
    PluginField<SDK::AGameModeBase*> WorldAuthorityGameMode;
    PluginField<UC::TArray<SDK::ULevel*>> WorldLevels;
    PluginField<UC::TArray<SDK::ULevel*>> WorldMakingVisibleLevels;
    PluginField<UC::TArray<SDK::ULevel*>> WorldMakingInvisibleLevels;
    PluginField<SDK::UWorld*> LevelOwningWorld;
    PluginField<SDK::AGameModeBase*> BaseGameStateAuthorityGameMode;
    PluginField<UC::TArray<SDK::APlayerState*>> BaseGameStatePlayerArray;
    PluginField<SDK::ENetRole> ActorRole;
    PluginField<SDK::USceneComponent*> ActorRootComponent;
    PluginField<SDK::APawn*> ControllerPawn;
    PluginField<SDK::APlayerState*> ControllerPlayerState;
};

/** Carries validated scan results from OnPluginLoadHooks into PluginInit. */
struct ResolvedAddresses
{
    bool RequiredReady = false;
    MappedReplayFields Mapped;
    std::uintptr_t IsPlayerInForgottenEngine = 0;
    std::uintptr_t ReadActorNetMode = 0;
    std::uintptr_t GetGameplayTimeSeconds = 0;
    std::uintptr_t GetWorldNumPlayerControllers = 0;
    std::uintptr_t GetWorldPlayerControllerIterator = 0;
    std::uintptr_t GetMassEnemySpawnSubsystem = 0;
    std::uintptr_t GetMassEnemyAiHandlerSubsystem = 0;
    std::uintptr_t GetCrAISpawnRequestSubsystem = 0;
    std::uintptr_t GetMassEntitySubsystem = 0;
    std::uintptr_t IsMassEntityValid = 0;
    std::uintptr_t BatchDestroyMassEntities = 0;
    std::uintptr_t GetSpawnerActiveAiCount = 0;
    std::uintptr_t EnemySpawnerFragmentType = 0;
    std::uintptr_t UnregisterExecutedSpawnerGuid = 0;
    std::uintptr_t HasRequiredCard = 0;
    std::uintptr_t SetRadiationLevel = 0;
    std::uintptr_t GetCharacterPlayerSaveData = 0;
    std::uintptr_t LoadPlayerCharacterData = 0;
    std::uintptr_t PreLoginAsync = 0;
    std::uintptr_t NetConnectionCleanUp = 0;
    std::uintptr_t GetMassSaveSubsystem = 0;
    std::uintptr_t FoundableGetIds = 0;
    std::uintptr_t FoundableGetItems = 0;
    std::uintptr_t FoundableBuilt = 0;
    std::uintptr_t FoundableFragment = 0;
    std::uintptr_t FoundableInventoryType = 0;
    std::uintptr_t FoundableFragmentType = 0;
    std::uintptr_t FoundableStorageType = 0;
    std::uintptr_t FoundableInitialize = 0;
    std::uintptr_t FoundableCopy = 0;
    std::uintptr_t FoundableDestroy = 0;
    std::uintptr_t FoundableRemove = 0;
    std::uintptr_t FoundableMerge = 0;
    std::uintptr_t FoundableDirty = 0;
    std::uintptr_t FoundableGenerate = 0;
    std::uintptr_t FoundableRegister = 0;
    std::uintptr_t FoundableWeakValid = 0;
    std::uintptr_t SaveInfectionActorRawData = 0;
    std::uintptr_t ConstructMapHelper = 0;
    std::uintptr_t RemoveMapEntry = 0;
    std::uintptr_t RemoveExecutedGuid = 0;
    std::uintptr_t MainEngineCompleted = 0;
    std::uintptr_t FlowExecute = 0;
    std::uintptr_t FlowDeactivate = 0;
    std::uintptr_t PopupExecute = 0;
    std::uintptr_t WaitFlowEventExecute = 0;
    std::uintptr_t ShowInfoPopupWindow = 0;
    std::uintptr_t CreateTransientTexture = 0;
    std::uintptr_t RetainObject = 0;
    std::uintptr_t ReleaseObject = 0;
#ifdef _DEBUG
    std::uintptr_t TimelineEventOnPlay = 0;
    std::uintptr_t TimelineEventOnCompleted = 0;
    std::uintptr_t GetWorldTimerManager = 0;
    std::uintptr_t FindTimer = 0;
    std::uintptr_t ClearTimer = 0;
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
};

/** Resolves the build-specific native contracts while the ModLoader scanner is valid. */
class Fingerprints final
{
public:
    /** Replaces address results; retains only the SDK-required late-field scanner until retirement. */
    static void Resolve(IPluginSelf* self, IPluginHookScanner* scanner, ResolvedAddresses& addresses);

    /** Resolves pending Blueprint parameter metadata from the game thread using the retained SDK scanner. */
    static bool ResolveFoundableVisibilityParameters(IPluginSelf* self,
        PluginFieldSpec& size, PluginFieldSpec& input);
    static void RetireLateFields() noexcept;

private:
    /** Emits one failure-only diagnostic for a rejected required contract group. */
    static void ReportResolutionFailure(IPluginSelf* self, const char* contract);

    /** Reports every unresolved field in a required batch with its requested and actual layout. */
    static void ReportUnresolvedFields(IPluginSelf* self,
        const PluginFieldSpec* const* fields, std::size_t count);

    /** Describes one compiled field or parameter layout that startup must verify. */
    struct CompiledFieldContract
    {
        const char* Key;
        const char* Type;
        const char* Member;
        std::int32_t Offset;
        std::uint32_t Size;
        bool Native;
    };

    /** Submits the required contracts without retaining scanner state or member addresses. */
    static bool VerifyCompiledFields(IPluginSelf* self, IPluginHookScanner* scanner,
        const CompiledFieldContract* contracts, std::size_t count);

    /** Resolves the world, level, player and authority fields used by Replay gameplay. */
    static bool ResolveMappedWorldContracts(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves saved progression, live timeline and Flow fields used by Replay. */
    static bool ResolveMappedFacilityContracts(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves GameState containers and FE1 replication-helper members. */
    static bool ResolveMappedGameStateFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves the reflected world-subsystem lookup parameter block. */
    static bool ResolveMappedSubsystemLookupFields(IPluginSelf* self,
        IPluginHookScanner* scanner, ResolvedAddresses& addresses);

    /** Resolves door and timeline save-data members used by FE1 reset and finale behavior. */
    static bool ResolveMappedSavedFacilityFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves the timeline event state and spawner containers. */
    static bool ResolveMappedTimelineFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves mapped parameter layouts for native megamachine progression calls. */
    static bool ResolveMegamachineParameters(IPluginSelf* self,
        IPluginHookScanner* scanner, ResolvedAddresses& addresses);

    /** Resolves public flow, wait and popup identity fields for mapped consumers. */
    static bool ResolveMappedPublicFlowFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);
    /** Resolves remaining spawner, infection, and saved-Mass fields once for common consumers. */
    static bool ResolveMappedSpawnerAndInfectionFields(IPluginSelf* self,
        IPluginHookScanner* scanner, ResolvedAddresses& addresses);
    /** Resolves the native MassActor fragment field and its live struct-size bound. */
    static bool ResolveMappedMassActorFragment(IPluginSelf* self,
        IPluginHookScanner* scanner, ResolvedAddresses& addresses);
    /** Resolves the inventory fragments, storage components, and inventory array field. */
    static bool ResolveMappedInventoryFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);
    /** Resolves each consumed FCrStorageItem member using its native struct declaration. */
    static bool ResolveMappedStorageItemFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);
    /** Resolves the consumed FAuSimpleItem and item database fields. */
    static bool ResolveMappedItemDataFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);
    /** Resolves both persistent identity maps on their existing subsystem owner. */
    static bool ResolveMappedPersistentIdFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves private flow state against the live class size and accepted native candidates. */
    static bool ResolveFlowFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves the inventory, storage, item and persistent registry fields used by Replay. */
    static bool ResolveMappedInventoryContracts(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks native reflected invocation blocks used by Replay and generated SDK wrappers. */
    static bool VerifyNativeParameterLayouts(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves all runtime fields and aggregate checks before the Server runtime gate. */
    static bool ResolveMappedContracts(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves the handler-map and entity-manager fields used by Mass admission. */
    static bool ResolveMassAdmissionFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves the pending-request map field used by spawner regeneration. */
    static bool ResolvePendingRequestField(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves the finished-spawner set and Mass fragment-size fields. */
    static bool ResolveOrdinarySpawnerFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves the saved foundable ownership map field. */
    static bool ResolveFoundableField(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves a map key or a verified fallback, following the caller when an offset is supplied. */
    static std::uintptr_t ResolveNativeAddress(IPluginHookScanner* scanner,
        IPluginSelf* self, const char* key, const char* pattern, int kind,
        std::int32_t followRel32At = -1, std::int32_t resultOffset = 0);

    /** Resolves one field using its exact build, candidates and layout request. */
    static bool ResolveNativeField(IPluginHookScanner* scanner,
        IPluginSelf* self, const char* key, const char* className, const char* member,
        std::uint32_t flags, std::uint32_t size, std::int32_t builtOffset,
        const PluginFieldCandidate* candidates, std::uint32_t candidateCount,
        std::int32_t* offset, std::uint32_t* resolvedSize);

    /** Validates the required offset and size for a private field. */
    static bool BindExactField(IPluginHookScanner* scanner, IPluginSelf* self, const char* key, const char* type,
        const char* member, std::int32_t expectedOffset, std::uint32_t size,
        const PluginFieldCandidate* candidates, std::uint32_t candidateCount, ResolvedNativeField& field);

    /** Requires loader size checks for the native aggregates that Replay passes, stores or indexes. */
    static bool VerifyNativeAggregateLayouts(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Resolves a required function-start address into the foundable group. */
    static bool BindAddress(IPluginHookScanner* scanner, IPluginSelf* self,
        std::uintptr_t& address, const char* key, const char* pattern);

    /** Resolves a required address using its explicit supported scan kind. */
    static bool BindAddress(IPluginHookScanner* scanner, IPluginSelf* self,
        std::uintptr_t& address, const char* key, const char* pattern, int kind,
        std::int32_t resultOffset = 0);

    /** Checks the Mass handler map, entity manager and validity primitive. */
    static bool ResolveMassAdmission(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the pending request subsystem and request-set layout. */
    static bool ResolvePendingRequest(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the native enemy finished set and per-GUID unregister operation. */
    static bool ResolveOrdinarySpawner(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the live door latch layout used by keycard validation. */
    static bool ResolveLiveDoorField(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

#ifdef _DEBUG
    /** Checks the three Debug timer primitives. */
    static bool ResolveDebugTimers(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);
    static bool ResolveDebugSpawnerFragmentFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);
#endif

    /** Collects required native groups in their existing scan order. */
    static bool ResolveRequired(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks Mass inventory, fragment and object lifetime accessors. */
    static bool ResolveFoundableMass(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks native storage lifecycle, slot operations and replication bookkeeping. */
    static bool ResolveFoundableStorage(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks item database access and native identity generation. */
    static bool ResolveFoundableItems(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the foundable operation groups and exact private map offsets. */
    static bool ResolveFoundable(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the native GameState infection writer. */
    static bool ResolveInfection(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the native reflected map constructor and removal operations. */
    static bool ResolveTimelineDevice(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the Mass execution set removal and shared save subsystem accessor. */
    static bool ResolveMassSpawnerFunctions(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the Mass save registry and executed set field sizes. */
    static bool ResolveMassSpawnerFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the native prerequisites for Mass spawner rearm. */
    static bool ResolveMassSpawner(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

#ifdef MODLOADER_CLIENT_BUILD
    /** Resolves popup, text and artwork capabilities required by Client presentation. */
    static bool ResolvePresentation(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves all artwork operations required by this build. */
    static bool ResolveArtwork(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);
#endif
};
}
