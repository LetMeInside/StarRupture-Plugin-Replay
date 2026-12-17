/** Declares FE1 progression, admission and RedKeycard policy. */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include "Facilities/FE1/FE1CompletedSavePolicy.h"

struct IPluginSelf;

namespace UC
{
    template<typename ArrayElementType>
    class TArray;
}
namespace SDK
{
    enum class ECrMegamachineState : std::uint8_t;
    class AActor;
    class ACrAISpawner;
    class ACrGameStateBase;
    class ACrMegamachineDoor;
    class ACrMegamachineMainEngine;
    class ACrTimelineEvent;
    class UClass;
    class ULevel;
    class UStruct;
    class UWorld;
    struct FGuid;
    struct FMegamachineTimelineDeviceSaveData;
}

namespace Replay
{
struct RegenerationCooldownTicket;
struct FacilityRuntimeState;
class SpawnerRegeneration;
struct FacilityResetPlan;
enum class CompletionMessageClassification : std::uint8_t;

/** Owns FE1 progression policy and dispatches its existing save-load evaluation. */
class FE1Progression final
{
public:
    /** Returns the immutable FE1 authored recipe and policy used by reset admission. */
    static const FacilityResetPlan& ResetPlan();

    /** Supplies FE1 selectors to the finale's shared native spawner evidence reads. */
    static SpawnerRegeneration OrdinarySpawnerOperations();

    /** Queues one evaluation after native experience restoration on ModLoader's game thread. */
    static void StartPendingSaveLoadRearm();

    /** Submits one expired cooldown to current occupancy, cell and native transaction admission. */
    static void OnRegenerationCooldownAdmission(const RegenerationCooldownTicket& ticket);

    /** Accepts the shared native completion and performs its existing reward insertion policy. */
    static bool ObserveLocalCompletion(SDK::ACrMegamachineMainEngine* station,
        CompletionMessageClassification classification);

    /** Captures scalar FE1 station state before shared native OnCompleted forwarding. */
    static CompletionMessageClassification CaptureLocalCompletionRecord(
        SDK::ACrMegamachineMainEngine* station);

    /** Returns the transient world-scoped classification captured at experience readiness. */
    static CompletionMessageClassification ReadPlaythroughClassification(SDK::UWorld* world);

    /** Classifies native progression once at the authoritative experience-ready boundary. */
    static CompletionMessageClassification ClassifyPlaythroughAtReadiness(SDK::UWorld* world);

    /** Reads global completion from the existing GameState replication helper. */
    static bool IsForgottenEngineActive(SDK::ACrGameStateBase* gameState,
        bool* active);

    /** Checks whether every authored cell affected by FE1 reset is unloaded. */
    static bool AreResetRelevantCellsUnloaded(SDK::UWorld* world);

    /** Confirms shared authority, occupancy and authored-cell regeneration admission. */
    static bool HasSharedRegenerationAdmission(SDK::UWorld* world);

    /** Reconsiders deferred save and vacancy admissions at the existing cell-residency edge. */
    static void ObserveResetCellResidency(SDK::UWorld* world);

    /** Finds the selected timeline record without adding or recreating a save entry. */
    static bool ReadStationRecord(SDK::ACrGameStateBase* gameState,
        SDK::FMegamachineTimelineDeviceSaveData** record);

    /** Requires matching Active progression and the exact activated Running station record. */
    static bool IsCompletedStationRecord(SDK::UWorld* world,
        const SDK::FMegamachineTimelineDeviceSaveData& record);

    /** Requires the current native Active state and exact activated Running station record. */
    static bool HasCurrentCompletedNativeState(SDK::UWorld* world);

    /** Limits replay card denial to the three FE1 card doors before powered entrance access. */
    static bool ShouldRestrictRedKeycardShortcut(
        const SDK::ACrMegamachineDoor* door);

    /** Observes one native spawner after checking class, admitted world, and bounds. */
    static void ObserveFacilitySpawnerBeginPlay(SDK::AActor* actor);

    /** Retires streamed class identities at world and plugin lifecycle boundaries. */
    static void ClearClassClassificationCache();

    /** Marks this save's current world for one completed-state admission check. */
    static void MarkSaveLoadRearmPending();

    /** Cancels pending or admitted state when its exact world ends. */
    static void CancelSaveLoadRearm(SDK::UWorld* world);

#ifdef _DEBUG
    /** Reports diagnostics for the previous native forwarding decision. */
    static void ReportKeycardValidation(SDK::ACrMegamachineDoor* door,
        bool restrictionActive, bool nativeValidationCalled, bool nativeValidationResult);

    /** Clears the same duplicate-log snapshots during plugin shutdown. */
    static void ClearKeycardDiagnostics();
#endif

private:
    /** Stores one class result only when the class has a validated native weak identity. */
    static void CacheNativeSpawnerClassMatch(const SDK::UStruct* classObject, bool matches);

    /** Evaluates the native completion predicate and optionally reports its current inputs. */
    static bool HasCompletedStationEvidence(SDK::UWorld* world,
        const SDK::FMegamachineTimelineDeviceSaveData* record,
        bool reportCurrentEvidence);

    /** Logs the same current native values used by shared reset admission. */
    static void ReportCurrentNativeCompletionEvidence(bool completed,
        bool nativeStateKnown, SDK::ECrMegamachineState nativeState,
        bool replicatedStateKnown, SDK::ECrMegamachineState replicatedState,
        bool stationRecordAvailable, bool exactRecord,
        std::int32_t stationState, bool activated);

    /** Reports captured native record and lifecycle evidence for one rejected completion. */
    static void LogRejectedLocalCompletion(const FacilityRuntimeState& state,
        const SDK::ACrMegamachineMainEngine* station, bool currentGlobalActive);

    /** Publishes one accepted native completion and awards its replay reward at most once per cycle. */
    static void CommitAcceptedLocalCompletion(FacilityRuntimeState& state,
        SDK::UWorld* world, CompletionMessageClassification classification);

    /** Shares the native station interpretation across admission and completion. */
    using SavedProgressionClassification = FE1CompletedSavePolicy::Classification;

    /** Names one native save classification for Replay's human readable logs. */
    static const char* SavedProgressionClassificationName(
        SavedProgressionClassification classification);

    /** Names one presentation classification for Replay's human readable logs. */
    static const char* PresentationClassificationName(
        CompletionMessageClassification classification);

    /** Names one native global state for Replay's human readable logs. */
    static const char* MegamachineStateName(SDK::ECrMegamachineState state);

    /** Names one native timeline-device state for Replay's human readable logs. */
    static const char* TimelineDeviceStateName(std::int32_t state);

    /** Separates a harmless deferral, rejected preflight, success and uncertain mutation. */
    enum class VacancyResetOutcome : std::uint8_t
    {
        RetryablePreflightDeferral,
        PreflightRejected,
        MutationUncertain,
        Succeeded
    };

    /** Runs one coordinator attempt and preserves its pre-write versus uncertain outcome. */
    static VacancyResetOutcome RunVacancyRegeneration(SDK::UWorld* world);

    /** Runs admitted ordinary and finale branches after the cooldown ticket is validated. */
    static void RunAdmittedRegenerationCooldown(
        const RegenerationCooldownTicket& ticket);

    /** Requires authority and the cached startup classification for this world. */
    static bool IsStartupCompletedSaveEligible(SDK::UWorld* world);

    /** Defers a completed save until aggregate occupancy is Outside and reset cells are unloaded. */
    static bool IsCompletedSaveAdmissionReady(SDK::UWorld* world);

    /** Rechecks only a saved Mass representation that blocked an earlier harmless preflight. */
    static bool IsDeferredFoundableRepresentationReady(SDK::UWorld* world);

    /** Queues the pending completed-save request after foundable native cleanup. */
    static void QueueDeferredFoundableSaveLoad(FacilityRuntimeState& facilityState);

    /** Checks one blocked inventory and scans cells only after its weak references retire.
     * @param world Current authoritative FE1 world.
     * @param facilityState FE1 lifecycle state holding the existing retry identity.
     */
    static void ObserveDeferredFoundableRepresentation(
        SDK::UWorld* world, FacilityRuntimeState& facilityState);

    /** Classifies only local progression states that native save records distinguish reliably. */
    static SavedProgressionClassification ClassifySavedProgression(SDK::UWorld* world);

    /** Classifies an inactive save from native radiation and any existing station record. */
    static SavedProgressionClassification ClassifyInactiveSavedProgression(
        SDK::ACrGameStateBase* gameState, std::int32_t radiation);

    /** Classifies an active save from the exact activated Running station record. */
    static SavedProgressionClassification ClassifyActiveSavedProgression(
        SDK::UWorld* world, SDK::ACrGameStateBase* gameState, std::int32_t radiation);

    /** Reads authoritative radiation through the generic reflected world-subsystem lookup. */
    static bool ReadNativeRadiationLevel(SDK::UWorld* world, std::int32_t* radiation);

    /** Matches one captured terminal callback to the current native completion cycle.
     * @param state Current FE1 lifecycle identities and pre-forward station snapshot.
     * @param station Exact native station whose OnCompleted callback is being processed.
     * @param currentGlobalActive Whether permanent FE progression is currently Active.
     * @return True only for an original, current replay, or recognized resumed completion.
     */
    static bool MatchesCapturedLocalCompletion(const FacilityRuntimeState& state,
        const SDK::ACrMegamachineMainEngine* station, bool currentGlobalActive);

    /** Commits the accepted native completion at its authoritative event boundary. */
    static void CommitNativeCompletionCycle(FacilityRuntimeState& state,
        SDK::UWorld* world);

    /** Receives ModLoader's game-thread continuation without retaining a callback-owned world. */
    static void RunPendingSaveLoadEvaluation(void* context);

    /** Consumes the matching request and invokes the reset's callback-independent entry point. */
    static void EvaluatePendingSaveLoad();

    /** Continues one validated completed-save admission after the cell-unloaded gate. */
    static void AdmitCompletedSaveRegeneration(SDK::UWorld* world);

    /** Denies the reset if the authored generator actor is resident in either FE1 cell. */
    static bool ConfirmNoResidentBackupGenerator(IPluginSelf* self, SDK::UWorld* world);

    /** Denies door mutation unless the three cells containing persistent FE1 doors are unloaded. */
    static bool ConfirmNoResidentFE1Doors(SDK::UWorld* world);

    /** Searches only the supplied FE1 cell for a resident native door actor. */
    static bool InspectFE1DoorCellActors(
        const UC::TArray<SDK::AActor*>* actors);

    /** Searches one validated FE1 level's actor array for the exact generator GUID. */
    static bool InspectBackupGeneratorCellActors(
        IPluginSelf* self, const UC::TArray<SDK::AActor*>* actors);

    /** Matches the three verified FE1 RedKeycard shortcut and Tech Stations doors. */
    static bool IsRedKeycardShortcutGuid(const SDK::FGuid& guid);

    /** Returns the fixed slot for one of the three exact FE1 RedKeycard door GUIDs.
     * @param guid Native persistent identity being matched.
     * @return Slot 0-2 for a selected door, or -1 when the GUID is unrelated.
     */
    static int32_t GetRedKeycardShortcutIndex(const SDK::FGuid& guid);

    /** Uses cached subsequent classification and existing entrance evidence. */
    static bool IsRedKeycardReplayArmed(SDK::UWorld* world);

    /** Reads the persistent historical-open bit, then the validated resident actor if needed. */
    static bool IsControlCenterEntranceOpened(SDK::UWorld* world);

    /** Reads the matched live historical-open byte from a currently validated door actor.
     * @param door The borrowed actor returned by the resident FE1 lookup.
     * @param wasOpened Receives the native historical-open flag when the binding is valid.
     * @return True when the field contract is resolved and the value was read.
     */
    static bool ReadLiveDoorWasOpened(
        const SDK::ACrMegamachineDoor* door, bool* wasOpened);

    /** Logs the exact unresolved B vent and unattributed GUID as independent observations. */
    static void ObserveUnresolvedIdentity(SDK::AActor* actor,
        const SDK::FGuid& spawnerGuid);

    /** Reports original native spawner initialization state only for successfully reset GUIDs. */
    static void ObserveResetSpawnerBeginPlay(SDK::AActor* actor,
        const SDK::FGuid& spawnerGuid);

    /** Matches the native spawner base through one cached resident class identity. */
    static bool IsNativeSpawnerActor(const SDK::AActor* actor);

    /** Adds copied GUID words once without retaining the actor or a native container iterator. */
    static void RecordObservedSpawnerGuid(const SDK::FGuid& spawnerGuid);

    /** Checks whether this GUID has already been reported during the admitted world. */
    static bool HasObservedSpawnerGuid(const SDK::FGuid& spawnerGuid);

    /** Checks copied native GUID words selected by the batch that actually completed. */
    static bool WasResetSpawnerGuid(const SDK::FGuid& spawnerGuid);

    /** Records spawner evidence only in the already-admitted world and authored bounds. */
    static void ObserveEligibleSpawner(SDK::AActor* actor, SDK::UWorld* actorWorld,
        const SDK::FGuid& spawnerGuid);

    /** Finds the unique powered entrance only in its verified resident FE1 cell.
     * @param world Current authoritative world supplied by the existing hook path.
     * @param entrance Receives a borrowed actor pointer valid only for this call chain.
     * @return True only when exactly one matching actor is resident in the verified cell.
     */
    static bool FindResidentPoweredEntrance(SDK::UWorld* world,
        SDK::ACrMegamachineDoor** entrance);

    /** Confirms cell membership and actor identity before exposing a borrowed entrance pointer.
     * @param world Current world whose level list is inspected.
     * @param level One level already supplied by that world's loaded level array.
     * @param entrance Receives the exact matching actor if found.
     * @param matches Counts exact entrance GUID matches across inspected levels.
     */
    static void FindPoweredEntranceInLevel(SDK::UWorld* world,
        SDK::ULevel* level, SDK::ACrMegamachineDoor** entrance, std::size_t* matches);

#ifdef _DEBUG
    /** Holds one bounded comparison of saved and resident keycard evidence. */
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
    static bool _debugSuppressionReported;

    /** Reads persistent and live entrance evidence for one exact card decision without using it.
     * @param queriedDoor Exact native card door currently being validated by the existing hook.
     * @param restrictionActive The already-computed Replay decision, used only in diagnostics.
     * @param snapshot Receives scalar door and entrance state; no actor reference is retained.
     */
    static void CollectRedKeycardDiagnosticEvidence(
        SDK::ACrMegamachineDoor* queriedDoor, bool restrictionActive,
        RedKeycardDiagnosticSnapshot* snapshot);

    /** Emits one line per changed observation for the selected FE1 card door.
     * @param doorIndex Fixed slot corresponding to one of the three exact card-door GUIDs.
     * @param snapshot Scalar decision and state values to compare and report.
     */
    static void ReportRedKeycardDiagnostic(int32_t doorIndex,
        const RedKeycardDiagnosticSnapshot& snapshot);

    /** Clears and invalidates the pending native creation timer for an exact Debug target. */
    static void SuppressNonEventSpawner(SDK::ACrAISpawner* spawner, SDK::UWorld* world,
        const SDK::FGuid& spawnerGuid);

#endif

    static SDK::UClass* _aiSpawnerClass;
};
}
