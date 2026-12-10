/** Declares FE1's original station and three-wave finale orchestration. */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace UC
{
    template<typename ArrayElementType>
    class TArray;
}
namespace SDK
{
    enum class ECrMegamachineDeviceState : std::uint8_t;
    class AActor;
    class ACrAISpawner;
    class ACrGameStateBase;
    class ACrMegamachineDoor;
    class ACrMegamachineMainEngine;
    class ACrTimelineEvent;
    class ULevel;
    class UClass;
    class UFunction;
    class UWorld;
    struct FGuid;
    struct FMegamachineTimelineDeviceSaveData;
}

namespace Replay
{
class SpawnerRegeneration;
/** Prepares and rearms the authored FE1 finale under its existing admission and residency gates. */
class FE1Finale final
{
public:
    /** Prepares only the existing station record after the full unloaded-case gate passes. */
    static bool PrepareFinaleReplayForWorld(SDK::UWorld* world);
    /** Checks completed finale retirement eligibility before ordinary reset writes begin. */
    static bool PreflightFinaleReplayForWorld(SDK::UWorld* world);

    /** Restores only an exact saved pre-finale stage after native actor initialization. */
    static bool PrepareIncompleteReplayRestoration(SDK::UWorld* world,
        std::uint8_t targetState, bool targetActivated);

    /** Re-arms the committed handoff for a native-saved station marker.
     * @param world Current authoritative world containing the saved station record.
     * @return True when transient handoff ownership is armed; false when its exact native state is unavailable.
     */
    static bool ResumePendingFinaleHandoff(SDK::UWorld* world);

    /** Arms the approved finale-only restart for an exact started replay save. */
    static bool PrepareInterruptedFinaleRecovery(SDK::UWorld* world);

    /** Observes bounded authored-cell residency for recovery and replay restoration. */
    static void ObserveReplayCellResidency(SDK::UWorld* world);

    /** Arms same-session recovery only after the interrupted finale is outside and unloaded. */
    static void ObserveSameSessionInterruptedFinale(SDK::UWorld* world);

    /** Drops restoration context when its owning world is retired. */
    static void CancelIncompleteReplayRestoration(SDK::UWorld* world);

    /** Verifies that a supplied station is the known authored instance, not a class peer. */
    static bool IsExactFinaleStation(const SDK::AActor* actor);

    /** Queues a post-tick inspection from an exact finale actor's natural BeginPlay callback. */
    static void ObserveFacilityTimelineBeginPlay(SDK::AActor* actor);

private:
    /** Stores handoff identity and radiation baseline after validating the native save marker.
     * @param world Current world that owns natural station and child callbacks.
     * @param radiation Current radiation value to preserve through the handoff.
     */
    static void ArmPendingFinaleHandoff(SDK::UWorld* world, int32_t radiation);

    /** Receives a prepared actor request after the native engine tick returns. */
    static void RunPendingFinaleActorInitialization(void* context);

    /** Holds station interaction closed until its resident timeline set is ready. */
    static bool ApplyFinaleReplayPreparation(SDK::UWorld* world,
        SDK::FMegamachineTimelineDeviceSaveData* record, int32_t radiation);

    /** Validates the known completed station record and untouched global progression. */
    static bool InspectFinaleReplayOwnerState(SDK::UWorld* world,
        SDK::FMegamachineTimelineDeviceSaveData** record, int32_t* radiation);

    /** Requires pristine final-spawner state for incomplete-save restoration only. */
    static bool ConfirmNoFinaleSpawnerWork(SDK::UWorld* world);
    /** Retires inactive finale Mass owners and verifies handles, observers, and requests. */
    static bool RetireInactiveFinaleSpawnerWork(SDK::UWorld* world);

    /** Counts resident finale actors from the direct, SDK-validated ULevel::Actors array. */
    static bool InspectFinaleCellResidency(SDK::UWorld* world,
        std::size_t* residentFinaleActors);

    /** Counts only the exact station, three child sequences, and 42 finale spawner GUIDs. */
    static bool CountResidentFinaleActors(const UC::TArray<SDK::AActor*>* actors,
        std::size_t* residentFinaleActors);

    /** Compares a native GUID to the verified finale-only admission manifest. */
    static bool IsFinaleSpawnerGuid(const SDK::FGuid& spawnerGuid);

    /** Collects one exact station and one placed child actor for each authored wave. */
    static bool CollectResidentFinaleActors(SDK::UWorld* world,
        SDK::ULevel* level,
        SDK::ACrMegamachineMainEngine** station,
        std::array<SDK::ACrTimelineEvent*, 3>* childTimelines);

    /** Reads the direct SDK actor array from the supplied, already-resident finale level. */
    static bool InspectOneFinaleCellLevel(SDK::ULevel* level,
        SDK::ACrMegamachineMainEngine** station,
        std::array<SDK::ACrTimelineEvent*, 3>* childTimelines);

    /** Adds exact resident station and child actors while rejecting duplicates. */
    static bool CollectOneFinaleCellActors(const UC::TArray<SDK::AActor*>* actors,
        SDK::ACrMegamachineMainEngine** station,
        std::array<SDK::ACrTimelineEvent*, 3>* childTimelines);

    /** Adds one station or wave actor after checking its exact authored identity. */
    static bool CollectFinaleActor(SDK::AActor* actor,
        SDK::ACrMegamachineMainEngine** station,
        std::array<SDK::ACrTimelineEvent*, 3>* childTimelines);

    /** Resolves the exact placed wave index from its existing sequence actor relationship. */
    static int32_t GetFinaleChildTimelineIndex(const SDK::AActor* actor);

    /** Filters unrelated actor callbacks through one cached native timeline base class. */
    static bool IsNativeTimelineEventActor(const SDK::AActor* actor);

    /** Validates the complete resident actor set before rewinding any sequence. */
    static bool ValidateResidentFinaleActors(
        SDK::ACrMegamachineMainEngine* station,
        const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines);

    /** Resets each original wave timeline and records one successful initialization per wave. */
    static bool RearmResidentFinaleChildren(
        const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines);

    /** Applies the prepared rearm once the exact station and all three waves are resident. */
    static bool ApplyPreparedFinaleToResidentActors(SDK::UWorld* world,
        SDK::ULevel* level);

    /** Arms same-session streaming correction after native finale rearm succeeds. */
    static bool ArmReplayStreamingContinuity(SDK::UWorld* world, SDK::ULevel* level);

    /** Retires the reset handoff and records its same-session streaming watch. */
    static bool CompletePreparedFinaleHandoff(SDK::UWorld* world, SDK::ULevel* level);

    /** Rewinds only the pristine local finale timelines and reapplies the saved station stage. */
    static bool ApplyIncompleteReplayRestorationToResidentActors(SDK::UWorld* world,
        SDK::ULevel* level);

    /** Rewinds the validated parent and child timelines, restores the exact local stage and verifies it. */
    static bool ResetIncompleteReplayTimelines(SDK::UWorld* world,
        SDK::ACrMegamachineMainEngine* station,
        const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines);

    /** Validates the exact saved pre-finale record and pristine timeline state before mutation. */
    static bool ValidateIncompleteReplayRestoration(
        SDK::UWorld* world, SDK::ACrMegamachineMainEngine* station,
        const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines);

    /** Applies the 42-GUID-only reset after finale cells and Mass work are absent. */
    static bool ApplyInterruptedFinaleRecovery(SDK::UWorld* world);

    /** Requires all 42 native finale Mass registrations and requests to be absent. */
    static bool ConfirmNoInterruptedFinaleMassWork(SDK::UWorld* world,
        SpawnerRegeneration* spawners);

    /** Preflights and unregisters only the selected 42 finale identities. */
    static bool ResetInterruptedFinaleSpawners(SDK::UWorld* world,
        bool globalActive, int32_t priorRadiation, std::size_t* resetCount);

    /** Rechecks the interrupted stage and publishes only its native station record. */
    static bool PublishInterruptedFinaleRestart(SDK::UWorld* world,
        SDK::ECrMegamachineDeviceState priorState, float priorTime,
        int32_t priorRadiation);

    /** Holds one recovery attempt until shared reset cells are naturally unloaded. */
    static void ObserveInterruptedFinaleRecovery(SDK::UWorld* world);

    /** Requires authoritative Outside occupancy and all authored reset cells unloaded. */
    static bool IsInterruptedFinaleRecoveryAdmissionReady(SDK::UWorld* world);

    /** Uses the latest bounded occupancy sample before polling finale-cell residency. */
    static bool IsInterruptedFinaleRecoveryObservationReady(SDK::UWorld* world);

    /** Revalidates both captured request evidence and temporary admission before mutation. */
    static bool IsInterruptedFinaleRecoveryMutationAdmitted(SDK::UWorld* world);

    /** Reads one exact authoritative activated finale-stage record without requiring vacancy. */
    static bool ReadInterruptedFinaleStationRecord(SDK::UWorld* world,
        SDK::FMegamachineTimelineDeviceSaveData** record);

    /** Revalidates the captured station state and exact world/load/attempt identities. */
    static bool IsInterruptedFinaleRecoverySnapshotCurrent(SDK::UWorld* world);

    /** Tracks loaded/unloaded generations without retaining actors or forcing streaming. */
    static void ObserveIncompleteReplayCellGeneration(SDK::UWorld* world);

    /** Latches a potentially partial finale-only mutation for its current load lifetime. */
    static bool FailInterruptedFinaleRecovery(SDK::UWorld* world, const char* reason);

    /** Recognizes only activated Started or AlienFormDetected local station records. */
    static bool IsInterruptedFinaleStage(SDK::ECrMegamachineDeviceState state);

    /** Matches only exact finale catalog GUIDs for the shared native spawner batch. */
    static bool ShouldResetFinaleSpawnerGuid(std::uint32_t a, std::uint32_t b,
        std::uint32_t c, std::uint32_t d, bool disableCommonAliens);

    /** Matches only the authored FE1 finale cells used by the 42-GUID selection. */
    static bool IsFinaleSpawnerResetCell(std::string_view cellName);

    /** Reads permanent global FE completion for shared spawner batch verification. */
    static bool ReadGlobalCompletion(SDK::ACrGameStateBase* gameState, bool* active);

    /** Confirms the saved pre-finale stage is still the target of an armed restoration. */
    static bool IsCurrentPreFinaleRestorationStage(SDK::UWorld* world);

    /** Advances the saved target between only the two exact zero-checkpoint pre-finale stages. */
    static bool RefreshIncompleteReplayTarget(SDK::UWorld* world);

    /** Retires only the current pre-finale stream watch after the local stage starts. */
    static void RetireIncompleteReplayStreamingWatch();

    /** Rejects a callback already applied to the current resident generation. */
    static bool IsRestorationGenerationAlreadyApplied();

    /** Indicates an active reset handoff or a current incomplete-replay stream watch. */
    static bool IsFinaleActorInitializationArmed();

    /** Updates cell generation and rejects callback work already done for that generation. */
    static bool ShouldIgnoreRestoredActorCallback(SDK::UWorld* world);

    /** Retires a queued continuation only when its prior actor level has streamed out. */
    static bool CanProcessFinaleActorCallback(SDK::AActor* actor,
        SDK::UWorld* world, SDK::ULevel** actorLevel);

    /** Applies the authored station setter without changing Core submission ownership. */
    static bool SetIncompleteReplayStationState(
        SDK::ACrMegamachineMainEngine* station, SDK::UFunction* stateSetter);

    /** Borrows and validates SetState from the exact resident station class before timeline mutation. */
    static SDK::UFunction* FindVerifiedStationStateSetter(SDK::ACrMegamachineMainEngine* station);

    /** Finishes one prepared restoration after verifying the published native station record. */
    static bool VerifyIncompleteReplayRestoration(SDK::UWorld* world,
        SDK::ACrMegamachineMainEngine* station);

    /** Retires this attempt after a failed or uncertain native restoration mutation. */
    static bool FailIncompleteReplayRestoration(SDK::UWorld* world,
        const char* reason);

    /** Scans only currently resident levels once for the authored finale cell. */
    static bool FindResidentFinaleCell(SDK::UWorld* world, SDK::ULevel** level);

    /** Reads only the exact station/timeline cell residency for stream generations. */
    static bool IsFinaleTimelineCellResident(SDK::UWorld* world, bool* resident);

    /** Requires exact authority, global completion and the saved stage before touching actors. */
    static bool IsValidIncompleteReplayRestorationRequest(SDK::UWorld* world,
        std::uint8_t targetState, bool targetActivated);

    /** Captures the validated replay stage and identities before waiting for authored actors. */
    static bool ArmIncompleteReplayRestoration(SDK::UWorld* world,
        std::uint8_t targetState, bool targetActivated);

    /** Rewinds the parent and restores the local station's authored core requirement. */
    static bool RearmResidentFinaleStation(SDK::UWorld* world,
        SDK::ACrMegamachineMainEngine* station);

    /** Calls the exact placed Blueprint setter through its supplied class metadata. */
    static bool SetFinaleStationMissingParts(
        SDK::ACrMegamachineMainEngine* station, SDK::UFunction* stateSetter);

    /** Confirms local station phase and unchanged Active/radiation after each preparation stage. */
    static bool VerifyPreparedFinaleState(SDK::UWorld* world,
        int32_t radiationBefore, bool localCoreRequirementRestored);

    /** Records one identified station or child-timeline role in the native finale cell.
     * @param actor Actor supplied by the BeginPlay callback.
     * @param actorBit Previously classified role bit for the exact station or child timeline.
     * @param levelForContinuation Receives the native level retained by the existing continuation.
     * @param packageName Receives the validated generated-cell package name.
     * @return True when all four native actor roles have been observed.
     */
    static bool RecordFinaleActorBeginPlay(SDK::AActor* actor, std::uint8_t actorBit,
        SDK::ULevel** levelForContinuation, std::string* packageName);

    /** Guards the one pending restoration mode independently from completed-save reset handoff. */
    static bool _incompleteReplayRestorationPrepared;

    /** Copies the native station stage selected from the current save record. */
    static std::uint8_t _incompleteReplayTargetState;

    /** Copies activation evidence paired with the saved station stage. */
    static bool _incompleteReplayTargetActivated;

    /** Rejects a restoration continuation from an earlier loaded-world lifetime. */
    static std::uint64_t _incompleteReplayWorldLoadIdentity;

    /** Rejects a restoration continuation after regeneration attempt identity changes. */
    static std::uint64_t _incompleteReplayAttemptIdentity;

#ifdef MODLOADER_CLIENT_BUILD
    /** Returns the existing station or child bit for a validated callback actor. */
    static std::uint8_t BeginPlayActorBit(const SDK::AActor* actor);

    static SDK::UClass* _timelineEventClass;
#endif
};
}
