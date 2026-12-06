/**
 * Owns Replay's ordinary and finale-spawner admission, facility reset staging,
 * native bindings, and copied world-local GUID evidence without retaining actors.
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#pragma push_macro("min")
#pragma push_macro("max")
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#include "plugin_interface.h"
#pragma pop_macro("max")
#pragma pop_macro("min")

#include "ReplayTimelineDeviceRegeneration.h"

namespace UC
{
    template <typename ArrayElementType>
    class TArray;
}

namespace SDK
{
    class AActor;
    class ACrGameStateBase;
    class ACrCharacterPlayerBase;
    class ACrMegamachineDoor;
    class ACrTimelineEvent;
    class ACrMegamachineMainEngine;
    class ACrAISpawner;
    class UWorld;
    class ULevel;
    class UMassEnemySpawnSubsystem;
    class UMassEnemyAiHandlerSubsystem;
    class UCrAISpawnRequestSubsystem;
    struct FGuid;
    struct FMegamachineTimelineDeviceSaveData;
}

namespace Replay
{
    class ReplayDoorRegeneration;
    class ReplayFoundableRegeneration;
    class ReplayInfectionRegeneration;
}

/**
 * Resolves the standalone occupancy predicate and observes admitted facility
 * spawners when their native actor lifecycle makes them available.
 */
class ReplayNativeBindings final
{
    friend class ReplayCompletionPresentation;
    friend class Replay::ReplayInfectionRegeneration;

public:
    /** Resolves mandatory Client predicates while ModLoader's scanner is valid. */
    /** @param self Plugin identity passed to the version-map resolver. */
    /** @param scanner Version map and initialization-time resolver. */
    /** @return True when every required Client binding is available. */
    static bool ResolveRequiredBindings(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Resolves a ModLoader map key with its matched native fallback fingerprint. */
    static std::uintptr_t ResolveNativeAddress(IPluginHookScanner* scanner,
        const IPluginSelf* self, const char* key, const char* pattern, int kind);

    /** Resolves a native function by following one matched in-function call site. */
    static std::uintptr_t ResolveNativeCallTarget(IPluginHookScanner* scanner,
        const IPluginSelf* self, const char* key, const char* callerPattern,
        int kind, std::int32_t callInstructionOffset);

    /** Resolves one field or class-size row through the interface 72 scanner contract. */
    static bool ResolveNativeField(IPluginHookScanner* scanner, const IPluginSelf* self,
        const char* key, const char* className, const char* member, std::uint32_t flags,
        std::uint32_t size, std::int32_t builtOffset,
        const PluginFieldCandidate* candidates, std::uint32_t candidateCount,
        std::int32_t* offset, std::uint32_t* resolvedSize);

    /** Caches runtime interfaces after ModLoader populates self->hooks. */
    /** @param self Live plugin interfaces available after the load-hook phase. */
    /** @return True when the runtime world accessor is available. */
    static bool InitializeRuntime(IPluginSelf* self);

    /** Installs the removable Client hook for native RedKeycard validation.
     * @return True when the hook is installed, or when this is a Server build.
     */
    static bool InstallKeycardProgressionRestriction();

    /** Clears transient admission and binding state during shutdown. */
    static void Shutdown();

    /** Associates save-load eligibility evaluation with the current world. */
    static void MarkSaveLoadRearmPending();

    /** Consumes the matching save-load request and admits only completed saves. */
    static void StartPendingSaveLoadRearm();

    /** Runs the unloaded FE1 reset using one config snapshot for the ordinary enemy batch. */
    /** @param world The candidate authoritative world; it is revalidated at entry. */
    /** @param cancelFinalePreparation Set on a failure after starting coordinated reset work. */
    /** @return True when the admitted ordinary enemy and foundable batches commit. */
    static bool ResetOrdinarySpawnerBatch(SDK::UWorld* world, bool& cancelFinalePreparation);

    /** Observes a callback-supplied actor only when it is a bounded FE spawner. */
    /** @param actor Actor supplied synchronously by ModLoader's BeginPlay callback. */
    static void ObserveFacilitySpawnerBeginPlay(SDK::AActor* actor);

    /** Schedules resident finale initialization only after save-load preparation. */
    static void ObserveFacilityTimelineBeginPlay(SDK::AActor* actor);

    /** Clears pending and admitted state for the ending world. */
    /** @param world World being torn down, or null during plugin shutdown. */
    static void CancelSaveLoadRearm(SDK::UWorld* world);

private:
    /** Describes the local player's facility occupancy result. */
    enum class OccupancyResult
    {
        Unknown,
        Outside,
        Inside
    };

    /** Gets GWorld through ModLoader's supported SDK-global interface. */
    static SDK::UWorld* CurrentWorld();

    /** Evaluates a pending request only after ModLoader dispatches to the game thread. */
    static void RunPendingSaveLoadEvaluation(void* context);

    /** Applies a prepared finale rearm after native actor initialization settles. */
    static void RunPendingFinaleActorInitialization(void* context);

    /** Resolves all Client Mass handler, manager and entity-validation bindings. */
    static bool ResolveMassAdmissionBindings(IPluginSelf* self,
        IPluginHookScanner* scanner);

    /** Resolves the native request subsystem and its validated request set layout. */
    static bool ResolvePendingRequestBindings(IPluginSelf* self,
        IPluginHookScanner* scanner);

    /** Resolves the authoritative finished-set and per-GUID unregister contracts. */
    static bool ResolveOrdinarySpawnerBindings(IPluginSelf* self,
        IPluginHookScanner* scanner);

    /** Applies save-load eligibility and invokes the reset's independent batch entry point. */
    static void EvaluatePendingSaveLoad();

    /** Prepares the station record after all unloaded-facility admission checks pass. */
    static bool PrepareFinaleReplayForWorld(SDK::UWorld* world);

    /** Commits the held station record after all save-load admission checks pass. */
    static bool ApplyFinaleReplayPreparation(SDK::UWorld* world,
        SDK::FMegamachineTimelineDeviceSaveData* record, int32_t radiation);

    /** Validates the completed-save station and returns its live record and radiation. */
    static bool InspectFinaleReplayOwnerState(SDK::UWorld* world,
        SDK::FMegamachineTimelineDeviceSaveData** record, int32_t* radiation);

    /** Checks finale-owned finished records, Mass registrations and queued requests. */
    static bool ConfirmNoFinaleSpawnerWork(SDK::UWorld* world);

    /** Checks only the existing authored finale facility levels for residency. */
    static bool InspectFinaleCellResidency(SDK::UWorld* world,
        std::size_t* residentFinaleActors);

    /** Reads the outermost package name through a supplied resident level's outer chain. */
    static bool GetLevelCellPackageName(SDK::ULevel* level, std::string* packageName);

    /** Confirms a borrowed level pointer is still listed by its authoritative world. */
    static bool IsLevelResidentInWorld(SDK::UWorld* world, SDK::ULevel* level);

    /** Counts finale GUID actors and exact replay actors in one loaded authored cell. */
    static bool CountResidentFinaleActors(const UC::TArray<SDK::AActor*>* actors,
        std::size_t* residentFinaleActors);

    /** Tests whether a copied four-word native GUID belongs to the finale set. */
    static bool IsFinaleSpawnerGuid(const SDK::FGuid& spawnerGuid);

    /** Applies timeline resets to naturally resident station and child actors. */
    static bool ApplyPreparedFinaleToResidentActors(SDK::UWorld* world, SDK::ULevel* level);

    /** Collects unique station and child actors from the exact authored finale cell. */
    static bool CollectResidentFinaleActors(SDK::UWorld* world, SDK::ULevel* level,
        SDK::ACrMegamachineMainEngine** station,
        std::array<SDK::ACrTimelineEvent*, 3>* childTimelines);

    /** Resolves and scans one already-resident authored facility level. */
    static bool InspectOneFinaleCellLevel(SDK::ULevel* level,
        SDK::ACrMegamachineMainEngine** station,
        std::array<SDK::ACrTimelineEvent*, 3>* childTimelines);

    /** Scans one already-loaded relevant level actor array for placed finale actors. */
    static bool CollectOneFinaleCellActors(const UC::TArray<SDK::AActor*>* actors,
        SDK::ACrMegamachineMainEngine** station,
        std::array<SDK::ACrTimelineEvent*, 3>* childTimelines);

    /** Adds one supplied station or child actor to the unique target set. */
    static bool CollectFinaleActor(SDK::AActor* actor,
        SDK::ACrMegamachineMainEngine** station,
        std::array<SDK::ACrTimelineEvent*, 3>* childTimelines);

    /** Verifies the exact authored station GUID before treating an actor as the target. */
    static bool IsExactFinaleStation(const SDK::AActor* actor);

    /** Validates the full resident target set before any sequence or station mutation. */
    static bool ValidateResidentFinaleActors(SDK::ACrMegamachineMainEngine* station,
        const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines);

    /** Resets each original child timeline once through its native timeline API. */
    static bool RearmResidentFinaleChildren(
        const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines);

    /** Rewinds the parent and restores the local station requirement.
     * @param world Authoritative world containing the native station record.
     * @param station Exact placed Control Station actor supplied by its BeginPlay path.
     * @return True when the local requirement is saved and state verification passes.
     */
    static bool RearmResidentFinaleStation(SDK::UWorld* world,
        SDK::ACrMegamachineMainEngine* station);

    /** Finds the exact placed wave timeline by its authored LevelSequence asset. */
    static int32_t GetFinaleChildTimelineIndex(const SDK::AActor* actor);

    /** Records a callback actor's exact finale role and shared resident level. */
    static bool RecordFinaleActorBeginPlay(SDK::AActor* actor, SDK::ULevel** level,
        std::string* packageName);

    /** Validates and resets one original sequence actor and its cached checkpoint. */
    static bool ResetFinaleTimeline(SDK::ACrTimelineEvent* timeline);

    /** Calls the placed station setter and clears only its local activation flag.
     * @param station Exact placed Control Station actor whose state is being restored.
     * @return True when the actor reports MissingParts with activation cleared.
     */
    static bool SetFinaleStationMissingParts(SDK::ACrMegamachineMainEngine* station);

    /** Verifies the expected station phase without changing global progression.
     * @param world Authoritative world containing the station and radiation state.
     * @param radiationBefore Replicated radiation value captured before reset work.
     * @param localCoreRequirementRestored Whether the station should be MissingParts/unactivated.
     * @return True when local station state, global Active, and radiation match.
     */
    static bool VerifyPreparedFinaleState(SDK::UWorld* world, int32_t radiationBefore,
        bool localCoreRequirementRestored);

    /** Marks and validates the one authoritative reset attempt for this world. */
    static bool AdmitOrdinarySpawnerBatch(SDK::UWorld* world);

    /** Resolves live target and preservation snapshots before any mutation.
     * @param disableCommonAliens The setting value captured once for this reset.
     */
    static bool PrepareOrdinarySpawnerBatch(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem** subsystem, void** finishedSpawnerGuids,
        std::size_t* matchingBefore,
        std::vector<std::array<std::uint32_t, 4>>* selectedGuids,
        std::vector<std::array<std::uint32_t, 4>>* preservedGuids,
        bool disableCommonAliens);

    /** Counts selected GUIDs still registered in the authoritative Mass handler map. */
    static bool InspectRegisteredSpawnerEntities(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* validSpawnerEntities,
        std::size_t* invalidSpawnerHandles);

    /** Checks selected GUIDs in the authoritative request queue without consuming work. */
    static bool InspectPendingSpawnRequests(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* pendingSelectedRequests);

    /** Resolves the request set in the supplied authoritative world's request subsystem. */
    static bool ReadLiveSpawnRequestSet(SDK::UWorld* world, void** requestSet);

    /** Counts queued requests belonging to the selected catalog GUIDs. */
    static std::size_t CountPendingSelectedRequests(const void* requestSet,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);

    /** Resolves the handler map instance directly from the supplied authoritative world. */
    static bool ReadLiveSpawnerMap(SDK::UWorld* world, void** spawners);

    /** Reads the manager pointer from the validated world Mass entity subsystem field. */
    static bool ReadWorldMassEntityManager(SDK::UWorld* world, void** entityManager);

    /** Counts selected handler entries and validates each mapped Mass handle. */
    static void CountSelectedSpawnerEntityStates(const void* spawners, void* entityManager,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* validSpawnerEntities, std::size_t* invalidSpawnerHandles);

    /** Checks whether the loaded save contains the known completed facility. */
    static bool IsCompletedSaveEligible(SDK::UWorld* world);

    /** Reads global completion from its existing authoritative GameState owner. */
    static bool IsForgottenEngineActive(SDK::ACrGameStateBase* gameState, bool* active);

    /** Checks whether the single standalone local player is inside the facility. */
    static OccupancyResult ReadLocalPlayerOccupancy(SDK::UWorld* world);

    /** Finds the original station's pre-existing persistent timeline record. */
    static bool ReadStationRecord(SDK::ACrGameStateBase* gameState,
        SDK::FMegamachineTimelineDeviceSaveData** record);

    /** Restricts the three verified FE1 card doors until the powered entrance was opened.
     * @param door Native door whose RequiredKeycard result is being queried.
     * @return True when Replay should deny native card validation.
     */
    static bool ShouldRestrictRedKeycardShortcut(
        const SDK::ACrMegamachineDoor* door);

    /** Matches a door key against the three verified FE1 RedKeycard targets.
     * @param guid Native persistent door GUID to compare.
     * @return True only for a verified FE1 shortcut door.
     */
    static bool IsRedKeycardShortcutGuid(const SDK::FGuid& guid);

    /** Returns the fixed diagnostic slot for one verified FE1 RedKeycard door. */
    static int32_t GetRedKeycardShortcutIndex(const SDK::FGuid& guid);

    /** Reads local station state to determine whether an FE1 replay is still in progress.
     * @param world Current world containing the station save record.
     * @return True while the armed local replay has not completed.
     */
    static bool IsRedKeycardReplayArmed(SDK::UWorld* world);

    /** Reads the powered Control Center entrance's saved opened flag.
     * @param world Current world containing the native door map.
     * @return True after the entrance has been opened during this replay.
     */
    static bool IsControlCenterEntranceOpened(SDK::UWorld* world);

    /** Reads the matched CL-130045 historical-open field from a validated live door. */
    static bool ReadLiveDoorWasOpened(const SDK::ACrMegamachineDoor* door,
        bool* wasOpened);

    /** Locates the unique powered entrance only in its verified resident FE1 cell. */
    static bool FindResidentPoweredEntrance(SDK::UWorld* world,
        SDK::ACrMegamachineDoor** entrance);

    /** Checks one resident cell and its local actor array for the exact entrance GUID. */
    static void FindPoweredEntranceInLevel(SDK::UWorld* world, SDK::ULevel* level,
        SDK::ACrMegamachineDoor** entrance, std::size_t* matches);

#ifdef MODLOADER_CLIENT_BUILD
    /** Resolves the live bWasOpened field required by FE1 shortcut release. */
    static bool ResolveLiveDoorWasOpenedField(IPluginSelf* self,
        IPluginHookScanner* scanner);
#endif

    /** Intercepts native required-card validation before door interaction changes state.
     * @param door Native door instance passed as the original method's this pointer.
     * @return Native validation result, or false for an early shortcut attempt.
     */
    static bool __fastcall HasRequiredCardDetour(
        SDK::ACrMegamachineDoor* door);

    /** Checks a native base class by walking only the supplied actor's class chain. */
    static bool IsActorClass(const SDK::AActor* actor, const char* className);

    /** Checks the actor root's world position against the configured facility box. */
    static bool IsInsideFacilityBounds(const SDK::AActor* actor);

    /** Reads the native SpawnerGuid property from the callback-supplied spawner. */
    static bool ReadSpawnerGuid(const SDK::ACrAISpawner* spawner, SDK::FGuid* spawnerGuid);

    /** Checks the supplied pawn's reflected superclass chain for the native player type. */
    static bool IsForgottenEnginePlayerClass(const SDK::AActor* actor);

    /** Compares native GUID words without invoking object lookup helpers. */
    static bool EqualGuid(const SDK::FGuid& left, const SDK::FGuid& right);

    /** Tests whether a copied four-word GUID has already been observed this world. */
    static bool HasObservedSpawnerGuid(const SDK::FGuid& spawnerGuid);

    /** Checks whether this native GUID belonged to the verified reset batch. */
    static bool WasResetSpawnerGuid(const SDK::FGuid& spawnerGuid);

    /** Captures the unresolved authored actor and unrelated observed GUID independently. */
    static void ObserveUnresolvedIdentity(SDK::AActor* actor,
        const SDK::FGuid& spawnerGuid);

    /** Reports selected spawner native state at its original BeginPlay path after a reset. */
    static void ObserveResetSpawnerBeginPlay(SDK::AActor* actor,
        const SDK::FGuid& spawnerGuid);

#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
    /** Stores only scalar evidence from the latest card-validation decision. */
    struct RedKeycardDiagnosticSnapshot
    {
        bool valid = false;
        bool restrictionActive = false;
        std::int8_t persistentRecord = -1;
        std::int8_t savedWasOpened = -1;
        std::int8_t entranceActorResident = -1;
        std::int8_t liveWasOpened = -1;
        std::int8_t entranceState = -1;
        std::int8_t queriedDoorState = -1;
        std::int8_t nativeValidationCalled = -1;
        std::int8_t nativeValidationResult = -1;
    };

    static std::array<RedKeycardDiagnosticSnapshot, 3> _lastRedKeycardDiagnostics;

    /** Resolves the timer operations used by native spawner cleanup before plugin startup. */
    static bool ResolveDebugSpawnerTimerBindings(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Cancels pending Mass creation for one authored non-event FE1 spawner at BeginPlay. */
    static void SuppressNonEventSpawner(SDK::ACrAISpawner* spawner, SDK::UWorld* world,
        const SDK::FGuid& spawnerGuid);

    /** Reads only the exact resident entrance in its verified World Partition cell. */
    static void CollectRedKeycardDiagnosticEvidence(SDK::ACrMegamachineDoor* queriedDoor,
        bool restrictionActive, RedKeycardDiagnosticSnapshot* snapshot);

    /** Logs a RedKeycard decision only when its scalar evidence changes. */
    static void ReportRedKeycardDiagnostic(int32_t doorIndex,
        const RedKeycardDiagnosticSnapshot& snapshot);

#endif

    /** Retains only copied native GUID words for preflight residency evidence. */
    static void RecordObservedSpawnerGuid(const SDK::FGuid& spawnerGuid);

    /** Resolves the live finished set from the validated native subsystem layout. */
    static bool ReadFinishedSpawnerGuids(SDK::UMassEnemySpawnSubsystem* subsystem,
        void** finishedSpawnerGuids);

    /** Copies selected reset targets and every finished record the batch must preserve.
     * @param disableCommonAliens The setting value captured once for this reset.
     * @return True when selected and preserved snapshots are consistent.
     */
    static bool CaptureFinishedGuidBatch(const void* finishedSpawnerGuids,
        std::size_t* matchingBefore,
        std::vector<std::array<std::uint32_t, 4>>* selectedGuids,
        std::vector<std::array<std::uint32_t, 4>>* preservedGuids,
        bool disableCommonAliens);

    /** Applies a fully admitted batch and captures global progression before mutation. */
    static bool ApplyAdmittedReset(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
        bool disableDoorResets, bool& cancelFinalePreparation);

    /** Prepares every regeneration batch before the admitted ordinary-spawner mutation. */
    static bool PrepareAndApplyRegenerationBatches(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
        bool globalActive, int32_t radiation, bool disableDoorResets,
        bool& cancelFinalePreparation);

    /** Prepares all enabled local batches before the first persistent mutation.
     * @param world Current authoritative world; resident targets are checked here.
     * @param entityManager Existing world-owned Mass entity manager used by foundables.
     * @param selectedEnemyTargets Number of ordinary spawner identities staged for reset.
     * @param timelineDevice, doors, infections, foundables Staged local reset owners.
     * @param disableDoorResets Whether only the door stage is skipped for this attempt.
     * @param cancelFinalePreparation Set when preflight must stop finale rearming.
     * @return True when all enabled batches are prepared without mutation.
     */
    static bool PrepareRegenerationBatches(SDK::UWorld* world, void* entityManager,
        std::size_t selectedEnemyTargets,
        Replay::ReplayTimelineDeviceRegeneration& timelineDevice,
        Replay::ReplayDoorRegeneration& doors,
        Replay::ReplayInfectionRegeneration& infections,
        Replay::ReplayFoundableRegeneration& foundables, bool disableDoorResets,
        bool& cancelFinalePreparation);

    /** Stages the backup generator and optional FE1 door records without mutation. */
    static bool PrepareTimelineAndDoorBatches(SDK::ACrGameStateBase* gameState,
        Replay::ReplayTimelineDeviceRegeneration& timelineDevice,
        Replay::ReplayDoorRegeneration& doors, bool disableDoorResets,
        bool& cancelFinalePreparation);

    /** Stages cysts, optional door controllers, and foundables before mutation; the flag is the reset-boundary setting. */
    static bool PrepareEncounterRegenerationBatches(SDK::UWorld* world,
        void* entityManager, std::size_t selectedEnemyTargets,
        Replay::ReplayInfectionRegeneration& infections,
        Replay::ReplayFoundableRegeneration& foundables, bool disableDoorResets,
        bool& cancelFinalePreparation);

    /** Commits infection records and then commits their prepared foundable inventories. */
    static bool CommitInfectionAndFoundableBatches(
        Replay::ReplayInfectionRegeneration& infections,
        Replay::ReplayFoundableRegeneration& foundables,
        bool generatorRecordRemoved, std::size_t selectedEnemyTargets,
        bool& cancelFinalePreparation);

    /** Validates the live world and native subsystem required by the commit stage.
     * @param world World whose identity must still match the active world.
     * @param subsystem Existing authoritative enemy spawn subsystem.
     * @param finishedSpawnerGuids Validated native set storage used by the reset.
     * @param cancelFinalePreparation Set when the required live context is unavailable.
     * @return True when the world, subsystem, set, and native removal binding are valid.
     */
    static bool ValidateGeneratorResetCommitContext(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
        bool& cancelFinalePreparation);

    /** Cancels finale preparation and reports failure after door/generator commit.
     * @param generatorRecordRemoved Whether the generator entry was removed and verified.
     * @param cancelFinalePreparation Output flag preventing later finale rearming.
     */
    static void ReportOrdinaryResetFailure(bool generatorRecordRemoved,
        bool& cancelFinalePreparation);

    /** Denies the reset if the authored generator actor is resident in either FE1 cell. */
    static bool ConfirmNoResidentBackupGenerator(SDK::UWorld* world);

    /** Requires all native doors from the three eligible FE1 cells to be nonresident. */
    static bool ConfirmNoResidentFE1Doors(SDK::UWorld* world);

    /** Scans only one verified cell's local actor array for native megamachine doors. */
    static bool InspectFE1DoorCellActors(const UC::TArray<SDK::AActor*>* actors);

    /** Searches one validated FE1 level's actor array for the exact generator GUID. */
    static bool InspectBackupGeneratorCellActors(const UC::TArray<SDK::AActor*>* actors);

    /** Reads one timeline actor's authored GUID through ModLoader object properties. */
    static bool ReadTimelineDeviceGuid(SDK::AActor* actor, SDK::FGuid* guid);

    /** Commits the prepared generator entry and ordinary spawner stage after revalidation. */
    static bool CommitGeneratorAndOrdinaryReset(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
        bool globalActive, int32_t radiation,
        Replay::ReplayTimelineDeviceRegeneration& timelineDevice,
        Replay::ReplayDoorRegeneration& doors,
        Replay::ReplayInfectionRegeneration& infections, bool disableDoorResets,
        bool* generatorRecordRemoved,
        bool& cancelFinalePreparation);

    /** Revalidates prepared state and commits the exact timeline-device record. */
    static bool CommitDoorAndTimelineDeviceReset(SDK::UWorld* world,
        Replay::ReplayTimelineDeviceRegeneration& timelineDevice,
        Replay::ReplayDoorRegeneration& doors,
        Replay::ReplayInfectionRegeneration& infections, bool disableDoorResets,
        bool* generatorRecordRemoved,
        bool& cancelFinalePreparation);

    /** Validates all prepared native state immediately before the first mutation. */
    static bool ValidatePreparedRegenerationBatches(SDK::UWorld* world,
        Replay::ReplayTimelineDeviceRegeneration& timelineDevice,
        Replay::ReplayDoorRegeneration& doors,
        Replay::ReplayInfectionRegeneration& infections,
        bool disableDoorResets);

    /** Commits the prepared door batch and reports its preserved-record postcondition.
     * @param doors Staged FE1-only GUID map batch.
     * @param cancelFinalePreparation Set when removal verification fails.
     * @return True when skipped or when every selected removal verifies successfully.
     */
    static bool CommitDoorRegenerationBatch(
        Replay::ReplayDoorRegeneration& doors,
        bool& cancelFinalePreparation);

    /** Emits one bounded summary of the generator record mutation result. */
    static void LogTimelineDeviceCommitResult(
        const Replay::ReplayTimelineDeviceRegeneration::CommitResult& result);

    /** Denies the batch unless every independently supported clean-case check passes. */
    static bool PreflightOrdinarySpawnerBatch(SDK::UWorld* world,
        std::size_t matchingFinishedRecords,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);

    /** Requires all selected ordinary spawner actors to be nonresident. */
    static bool ConfirmNoResidentCatalogActors(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);

    /** Requires selected spawner registrations and pending requests to be absent. */
    static bool ConfirmNoNativeSpawnerWork(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);

    /** Validates the current authoritative game-thread and finished-set snapshot gates. */
    static bool CanInspectOrdinarySpawnerBatch(SDK::UWorld* world,
        std::size_t matchingFinishedRecords,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);

    /** Enumerates actor arrays only in currently resident catalog facility cells. */
    static bool InspectCatalogActorResidency(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* residentCatalogActors);

    /** Checks native spawner actors in one already-resident level actor array. */
    static bool InspectOneResidentLevelActors(const UC::TArray<SDK::AActor*>* actors,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* residentCatalogActors);

    /** Counts reset-selected catalog GUIDs in live state without consulting save data.
     * @param disableCommonAliens The setting value captured once for this reset.
     * @return The matching finished-record count.
     */
    static std::size_t CountFinishedCatalogGuids(const void* finishedSpawnerGuids,
        bool disableCommonAliens);

    /** Selects catalog records for removal, preserving common vents when configured.
     * @param disableCommonAliens The setting value captured once for this reset.
     * @return True when the GUID is part of the removal batch.
     */
    static bool ShouldResetFinishedSpawnerGuid(std::uint32_t a, std::uint32_t b,
        std::uint32_t c, std::uint32_t d, bool disableCommonAliens);

    /** Removes the preflighted batch through the original native per-GUID operation. */
    static bool ApplyFinishedSpawnerReset(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
        bool globalActiveBefore, int32_t radiationBefore);

    /** Verifies target removal, preserved-record integrity and global progression after mutation. */
    static bool VerifyFinishedSpawnerReset(SDK::UWorld* world,
        void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
        std::size_t removed, bool globalActiveBefore, int32_t radiationBefore);

    /** Counts a GUID snapshot's values in the live finished set. */
    static std::size_t CountGuidSnapshot(const void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& guids);

    /** Captures every live finished GUID word not selected for this reset batch.
     * @param disableCommonAliens The setting value captured once for this reset.
     * @return A copy of all finished GUIDs that the batch must preserve.
     */
    static std::vector<std::array<std::uint32_t, 4>> SnapshotPreservedFinishedGuids(
        const void* finishedSpawnerGuids, bool disableCommonAliens);

    static IPluginSelf* _self;
    static HookHandle _hasRequiredCardHook;
    static std::uintptr_t _hasRequiredCardAddress;
    static bool _nativeBindingsResolved;
    static bool _saveLoadRearmPending;
    static bool _resetBatchAttempted;
    static bool _resetBatchApplied;
    static bool _runtimeEvaluationQueued;
    static bool _finaleReplayAttempted;
    static bool _finaleReplayPrepared;
    static bool _finaleActorEvaluationQueued;
    static std::uint8_t _finaleChildTimelineMask;
    static int32_t _finaleRadiationBefore;
    static SDK::UWorld* _finaleReplayWorld;
    static SDK::ULevel* _finaleReplayLevel;
    static std::uint8_t _finaleActorBeginPlayMask;
    static SDK::UWorld* _pendingRearmWorld;
    static SDK::UWorld* _eligibleWorld;
    static SDK::UWorld* _resetBatchWorld;
    static std::vector<std::array<std::uint32_t, 4>> _observedSpawnerGuids;
    static std::vector<std::array<std::uint32_t, 4>> _resetSpawnerGuids;
#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
    static bool _debugSuppressionReported;
#endif
};
