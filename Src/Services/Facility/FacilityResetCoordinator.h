/** Declares the synchronous staged reset boundary for a supplied facility plan. */
#pragma once

#ifdef MODLOADER_CLIENT_BUILD
#include "Services/Regeneration/SpawnerRegeneration.h"
#include "Services/Regeneration/TimelineDeviceRegeneration.h"
#include "Services/Regeneration/DoorRegeneration.h"
#include "Services/Regeneration/InfectionRegeneration.h"
#include "Services/Regeneration/FoundableRegeneration.h"
#include "Services/Regeneration/MassSpawnerRearm.h"

namespace Replay
{
struct FacilityRuntimeState;

/** Supplies the authored reset recipe and the existing concrete admission checks. */
struct FacilityResetPlan
{
    SpawnerResetSelection Spawners;
    std::array<std::uint32_t, 4> TimelineDeviceGuid;
    std::span<const DoorResetTarget> Doors;
    std::span<const InfectionPlacement> Cysts;
    std::span<const InfectionAreaPlacement> Controllers;
    std::span<const std::string_view> InfectionCells;
    FoundableLootDefinition Foundables;
    MassSpawnerRearmTarget MassSpawner;
    bool (*IsResetEligible)(SDK::UWorld* world);
    bool (*HasSharedRegenerationAdmission)(SDK::UWorld* world);
    bool (*ConfirmNoResidentTimelineDevice)(IPluginSelf* self, SDK::UWorld* world);
    bool (*ConfirmNoResidentDoors)(SDK::UWorld* world);
    const char* FacilityName;
    const char* TimelineDeviceName;
    const char* TimelineDeviceShortName;
    const char* MassSpawnerName;
};

/** Runs one reset using borrowed plan, runtime state and loader interfaces. */
class FacilityResetCoordinator final
{
public:
    /** Borrows the admission inputs for the duration of a synchronous batch. */
    FacilityResetCoordinator(IPluginSelf* self, const FacilityResetPlan& plan, FacilityRuntimeState& state);

    /** Runs the admitted unloaded enemy and foundable reset for one authoritative world. */
    bool ResetOrdinarySpawnerBatch(SDK::UWorld* world, bool& cancelFinalePreparation,
        bool vacancyAdmission = false);

private:
    /** Enforces one attempt per authoritative world and the evidence-backed save admission. */
    bool AdmitOrdinarySpawnerBatch(SDK::UWorld* world, bool vacancyAdmission,
        bool& cancelFinalePreparation);

    /** Applies the supplied facility-independent shared regeneration admission contract. */
    bool HasSharedResetAdmission(SDK::UWorld* world) const;

    /** Validates current vacancy evidence and retires only a safely completed prior attempt. */
    bool PrepareVacancyAttempt(SDK::UWorld* world);

    /** Clears the completed attempt's facility-local guards before a new vacancy attempt. */
    void RetireCompletedVacancyAttempt();

    /** Checks the game-thread, facility eligibility and native subsystem admission contract. */
    bool IsNativeResetAdmissionReady(SDK::UWorld* world);

    /** Applies the verified native mutation and retains its exact GUIDs for later observation. */
    bool ApplyAdmittedReset(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
        bool disableDoorResets, bool& cancelFinalePreparation);

    /** Stages facility-local devices, doors, infections, and foundables before commit. */
    bool PrepareAndApplyRegenerationBatches(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
        bool globalActive, int32_t radiation, bool disableDoorResets,
        bool& cancelFinalePreparation);

    /** Commits prepared infection state before its linked foundable inventories. */
    bool CommitInfectionAndFoundableBatches(
        Replay::InfectionRegeneration& infections,
        Replay::FoundableRegeneration& foundables,
        bool timelineRecordRemoved, std::size_t selectedEnemyTargets,
        bool& cancelFinalePreparation);

    /** Commits the staged timeline device record and ordinary reset after final validation. */
    bool CommitTimelineAndOrdinaryReset(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
        bool globalActive, int32_t radiation,
        Replay::TimelineDeviceRegeneration& timelineDevice,
        Replay::DoorRegeneration& doors,
        Replay::InfectionRegeneration& infections, bool disableDoorResets,
        bool* timelineRecordRemoved,
        bool& cancelFinalePreparation);

    /** Cancels finale preparation and reports an ordinary reset failure after device commit. */
    void ReportOrdinaryResetFailure(bool timelineRecordRemoved,
        bool& cancelFinalePreparation);

    /** Validates the live world and native subsystem required by the commit stage. */
    bool ValidateTimelineResetCommitContext(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
        bool& cancelFinalePreparation);

    /** Commits verified door and timeline records after validating the staged reset state. */
    bool CommitDoorAndTimelineDeviceReset(SDK::UWorld* world,
        Replay::TimelineDeviceRegeneration& timelineDevice,
        Replay::DoorRegeneration& doors,
        Replay::InfectionRegeneration& infections, bool disableDoorResets,
        bool* timelineRecordRemoved,
        bool& cancelFinalePreparation);

    /** Revalidates every staged map and the authoritative world before mutation. */
    bool ValidatePreparedRegenerationBatches(SDK::UWorld* world,
        Replay::TimelineDeviceRegeneration& timelineDevice,
        Replay::DoorRegeneration& doors,
        Replay::InfectionRegeneration& infections, bool disableDoorResets);

    /** Removes verified door records and confirms all unrelated saved entries remain intact. */
    bool CommitDoorRegenerationBatch(
        Replay::DoorRegeneration& doors, bool& cancelFinalePreparation);

    /** Emits one bounded summary of the timeline device record mutation result. */
    void LogTimelineDeviceCommitResult(
        const Replay::TimelineDeviceRegeneration::CommitResult& result);

    /** Prepares the timeline device record, infection, and foundable batches without mutating them. */
    bool PrepareRegenerationBatches(SDK::UWorld* world,
        void* entityManager, std::size_t selectedEnemyTargets,
        Replay::TimelineDeviceRegeneration& timelineDevice,
        Replay::DoorRegeneration& doors,
        Replay::InfectionRegeneration& infections,
        Replay::FoundableRegeneration& foundables, bool disableDoorResets,
        bool& cancelFinalePreparation);

    /** Prepares the generator and optional door records without changing persistent state. */
    bool PrepareTimelineAndDoorBatches(
        SDK::ACrGameStateBase* gameState,
        Replay::TimelineDeviceRegeneration& timelineDevice,
        Replay::DoorRegeneration& doors, bool disableDoorResets,
        bool& cancelFinalePreparation);

    /** Stages cysts, optional door-controller records, and foundable inventories before mutation. */
    bool PrepareEncounterRegenerationBatches(SDK::UWorld* world,
        void* entityManager, std::size_t selectedEnemyTargets,
        Replay::InfectionRegeneration& infections,
        Replay::FoundableRegeneration& foundables,
        bool disableDoorResets, bool& cancelFinalePreparation);
    IPluginSelf* _self;
    const FacilityResetPlan& _plan;
    FacilityRuntimeState& _state;
    SpawnerRegeneration _spawners;

};
}
#endif
