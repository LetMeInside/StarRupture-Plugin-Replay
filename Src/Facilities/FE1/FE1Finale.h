/** Declares FE1's original station and three-wave finale orchestration. */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace UC
{
    template<typename ArrayElementType>
    class TArray;
}
namespace SDK
{
    class AActor;
    class ACrAISpawner;
    class ACrGameStateBase;
    class ACrMegamachineDoor;
    class ACrMegamachineMainEngine;
    class ACrTimelineEvent;
    class ULevel;
    class UWorld;
    struct FGuid;
    struct FMegamachineTimelineDeviceSaveData;
}

namespace Replay
{
/** Prepares and rearms the authored FE1 finale under its existing admission and residency gates. */
class FE1Finale final
{
public:
    /** Prepares only the existing station record after the full unloaded-case gate passes. */
    static bool PrepareFinaleReplayForWorld(SDK::UWorld* world);

    /** Verifies that a supplied station is the known authored instance, not a class peer. */
    static bool IsExactFinaleStation(const SDK::AActor* actor);

    /** Queues one post-tick scan after all four original finale actors begin play. */
    static void ObserveFacilityTimelineBeginPlay(SDK::AActor* actor);

private:
    /** Receives a prepared actor request after the native engine tick returns. */
    static void RunPendingFinaleActorInitialization(void* context);

    /** Holds station interaction closed until its resident timeline set is ready. */
    static bool ApplyFinaleReplayPreparation(SDK::UWorld* world,
        SDK::FMegamachineTimelineDeviceSaveData* record, int32_t radiation);

    /** Validates the known completed station record and untouched global progression. */
    static bool InspectFinaleReplayOwnerState(SDK::UWorld* world,
        SDK::FMegamachineTimelineDeviceSaveData** record, int32_t* radiation);

    /** Requires the verified finale GUIDs to have no saved finish, live entity, or request. */
    static bool ConfirmNoFinaleSpawnerWork(SDK::UWorld* world);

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

    /** Rewinds the parent and restores the local station's authored core requirement. */
    static bool RearmResidentFinaleStation(SDK::UWorld* world,
        SDK::ACrMegamachineMainEngine* station);

    /** Calls the exact placed Blueprint setter through its supplied class metadata. */
    static bool SetFinaleStationMissingParts(
        SDK::ACrMegamachineMainEngine* station);

    /** Confirms local station phase and unchanged Active/radiation after each preparation stage. */
    static bool VerifyPreparedFinaleState(SDK::UWorld* world,
        int32_t radiationBefore, bool localCoreRequirementRestored);

    /** Records one exact finale callback role and its shared callback-supplied level. */
    static bool RecordFinaleActorBeginPlay(SDK::AActor* actor,
        SDK::ULevel** levelForContinuation, std::string* packageName);

#ifdef MODLOADER_CLIENT_BUILD
    /** Returns the existing station or child bit for a validated callback actor. */
    static std::uint8_t BeginPlayActorBit(const SDK::AActor* actor);
#endif
};
}
