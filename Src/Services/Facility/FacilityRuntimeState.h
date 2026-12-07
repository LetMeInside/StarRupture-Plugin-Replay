/** Stores one facility's current load admission and borrowed gameplay evidence. */
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace SDK
{
    class UWorld;
    class ULevel;
}

namespace Replay
{
/** Owns copied GUID observations and world-keyed guards for one registered facility.
 * World and level references are borrowed and validated by their existing consumers.
 */
struct FacilityRuntimeState
{
    bool SaveLoadRearmPending = false;
    bool SaveLoadAdmissionWaitingForCells = false;
    bool VacancyAdmissionWaitingForCells = false;
    bool ResetCellResidencyKnown = false;
    bool ResetRelevantCellsResident = false;
    bool ResetBatchAttempted = false;
    bool ResetBatchApplied = false;
    bool ResetBatchMutationStarted = false;
    bool RuntimeEvaluationQueued = false;
    bool FinaleReplayAttempted = false;
    bool FinaleReplayPrepared = false;
    bool FinaleReplayHandoffRetired = false;
    bool FinaleActorEvaluationQueued = false;
    bool FinaleRecoveryPending = false;
    bool FinaleRecoveryMutationStarted = false;
    bool FinaleRecoveryAdmissionConsumed = false;
    bool FinaleRecoveryPriorActivated = false;
    bool IncompleteReplayRestorationFailed = false;
    bool IncompleteReplayStreamingWatch = false;
    bool IncompleteReplayCellResidencyKnown = false;
    bool IncompleteReplayCellResident = false;
    std::uint8_t FinaleChildTimelineMask = 0;
    std::int32_t FinaleRadiationBefore = -1;
    SDK::UWorld* PendingRearmWorld = nullptr;
    SDK::UWorld* EligibleWorld = nullptr;
    SDK::UWorld* ResetBatchWorld = nullptr;
    SDK::UWorld* FinaleReplayWorld = nullptr;
    SDK::ULevel* FinaleReplayLevel = nullptr;
    std::uint8_t FinaleActorBeginPlayMask = 0;
    std::uint64_t WorldLoadIdentity = 0;
    std::uint64_t VacancyIntervalIdentity = 0;
    std::uint64_t RegenerationAttemptIdentity = 0;
    std::uint64_t PreparedFinaleHandoffIdentity = 0;
    std::uint64_t QueuedContinuationIdentity = 0;
    std::uint64_t FinaleContinuationIdentity = 0;
    std::uint64_t FinaleRecoveryWorldLoadIdentity = 0;
    std::uint64_t FinaleRecoveryAttemptIdentity = 0;
    std::uint8_t FinaleRecoveryPriorState = 0;
    float FinaleRecoveryPriorTime = 0.0f;
    std::uint64_t IncompleteReplayRestorationGeneration = 0;
    std::uint64_t IncompleteReplayRestoredGeneration = 0;
    std::uint64_t VacancyParticipantIdentity = 0;
    std::uint64_t VacancyPawnIdentity = 0;
    std::uint64_t VacancyAbilitySystemIdentity = 0;
    std::uint64_t PendingLocalCompletionWorldLoadIdentity = 0;
    std::uint64_t PendingLocalCompletionAttemptIdentity = 0;
    std::uint64_t LocalCompletionPriorWorldLoadIdentity = 0;
    std::uint64_t LocalCompletionPriorAttemptIdentity = 0;
    std::uint8_t PendingCompletionPriorRecordState = 0;
    float PendingCompletionPriorRecordTime = 0.0f;
    bool PendingCompletionPriorRecordActivated = false;
    bool PendingCompletionPriorRecordKnown = false;
    bool LocalCompletionPriorGlobalCompletionActive = false;
    bool LocalCompletionPriorGlobalCompletionKnown = false;
    std::uint8_t LocalCompletionPriorRecordState = 0;
    float LocalCompletionPriorRecordTime = 0.0f;
    bool LocalCompletionPriorRecordActivated = false;
    bool LocalCompletionPriorRecordKnown = false;
    double VacancyStartUnpausedSeconds = 0.0;
    bool VacancyDeadlineArmed = false;
    bool VacancyEligible = false;
    bool VacancyObservationActive = false;
    bool VacancyOccupancyKnown = false;
    bool VacancyOccupied = false;
    bool VacancyCycleComplete = false;
    bool VacancyEntryObserved = false;
    bool VacancyDepartureQualified = false;
    bool VacancyFailureLatched = false;
    SDK::UWorld* VacancyWorld = nullptr;
    std::vector<std::array<std::uint32_t, 4>> ObservedSpawnerGuids{};
    std::vector<std::array<std::uint32_t, 4>> ResetSpawnerGuids{};
};
}
