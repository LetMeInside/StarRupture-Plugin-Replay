/** Stores one facility's current load admission and borrowed gameplay evidence. */
#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include "Facilities/FacilityDefinition.h"

namespace SDK
{
    class UWorld;
}

namespace Replay
{
/** Records the last fully verified native regeneration stage for failure diagnostics. */
enum class ResetMutationStage : std::uint8_t
{
    None,
    OrdinarySpawners,
    Doors,
    BackupGenerator,
    Infections,
    Foundables,
    OrdinaryMassSpawner,
    FinaleMassSpawners,
    ControlStation,
    GlobalProgression,
    Complete
};

/** Owns copied GUID observations and world-keyed guards for one registered facility.
 * World and level references are borrowed and validated by their existing consumers.
 */
struct FacilityRuntimeState
{
    bool SaveLoadRearmPending = false;
    bool SaveLoadAdmissionDeferred = false;
    bool RegenerationCooldownAdmissionWaiting = false;
    bool RegenerationCooldownAdmissionAttempted = false;
    bool ResetCellResidencyKnown = false;
    bool ResetRelevantCellsResident = false;
    bool ResetBatchAttempted = false;
    bool ResetBatchApplied = false;
    bool ResetBatchMutationStarted = false;
    bool ProgressionClassificationInitialized = false;
    bool CompletedSaveAdmissionEligible = false;
    CompletionMessageClassification PlaythroughClassification =
        CompletionMessageClassification::Unknown;
    SDK::UWorld* PlaythroughClassificationWorld = nullptr;
    std::uint8_t LocalCompletionPriorClassification = 0;
    ResetMutationStage ResetLastCompletedStage = ResetMutationStage::None;
    bool FoundableRepresentationRetryPending = false;
    bool FoundableRepresentationUsesInputContainer = false;
    bool RuntimeEvaluationQueued = false;
    std::int32_t RegenerationRadiationBefore = -1;
    SDK::UWorld* PendingRearmWorld = nullptr;
    SDK::UWorld* EligibleWorld = nullptr;
    SDK::UWorld* ResetBatchWorld = nullptr;
    std::uint32_t FoundableRepresentationPersistentId = 0;
    std::array<std::uint32_t, 4> FoundableRepresentationSpawnerGuid{};
    std::uint64_t WorldLoadIdentity = 0;
    std::uint64_t RegenerationCooldownIdentity = 0;
    std::uint64_t RegenerationAttemptIdentity = 0;
    std::uint64_t QueuedContinuationIdentity = 0;
    std::uint64_t PendingLocalCompletionWorldLoadIdentity = 0;
    std::uint64_t PendingLocalCompletionAttemptIdentity = 0;
    std::uint64_t LocalCompletionPriorWorldLoadIdentity = 0;
    std::uint64_t LocalCompletionPriorAttemptIdentity = 0;
    bool PendingCompletionDepartureQualified = false;
    bool LocalCompletionPriorGlobalCompletionActive = false;
    bool LocalCompletionPriorGlobalCompletionKnown = false;
    std::int32_t LocalCompletionPriorRecordState = -1;
    float LocalCompletionPriorRecordTime = -1.0f;
    bool LocalCompletionPriorRecordActivated = false;
    double RegenerationCooldownStartGameplaySeconds = 0.0;
    bool RegenerationCooldownArmed = false;
    bool RegenerationCooldownExpired = false;
    bool VacancyObservationActive = false;
    bool VacancyOccupancyKnown = false;
    bool VacancyOccupied = false;
    bool VacancyCycleComplete = false;
    bool VacancyEntryObserved = false;
    bool VacancyDepartureQualified = false;
    bool VacancyFailureLatched = false; // Cleared when BeginWorld starts a new transient world-load lifetime.
    SDK::UWorld* VacancyWorld = nullptr;
    std::vector<std::array<std::uint32_t, 4>> ObservedSpawnerGuids{};
    std::vector<std::array<std::uint32_t, 4>> ResetSpawnerGuids{};
};
}
