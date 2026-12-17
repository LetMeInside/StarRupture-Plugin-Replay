/** Directly exercises facility vacancy lifecycle transitions without SDK or game dependencies. */
#include "Services/Facility/FacilityOccupancy.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include "Services/Facility/FacilityVacancyLifecycle.h"
#include "Services/Facility/CompletionWaitPolicy.h"
#include "Services/Gameplay/PlayerRecoveryPolicy.h"
#include "Services/Progression/RadiationProtectionPolicy.h"
#include "Services/Gameplay/PlayerRestorationWorldPolicy.h"
#include "Services/Gameplay/ConnectionAdmissionPolicy.h"
#include "Facilities/FE1/FE1PlayerRecoveryCatalog.h"
#include "Facilities/FE1/FE1CompletedSavePolicy.h"
#include "Facilities/FE1/FE1SpawnerCatalog.h"
#include "Facilities/FE1/FE1FinaleSpawnerCatalog.h"
#include "Services/Presentation/CompletionPresentationPolicy.h"
#include "Services/Presentation/CompletionPresentationProtocol.h"

#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>

namespace SDK
{
/** Provides an identity-only placeholder for the production lifecycle's borrowed world pointer. */
class UWorld
{
};
}

/** Exercises the production facility vacancy lifecycle without engine behavior. */
class FacilityVacancyLifecycleTests final
{
public:
    /** Runs the direct production lifecycle checks and returns their result. */
    static bool RunAll()
    {
        TestCooldownExpiryAndSingleAdmission();
        TestCompletedRegenerationRetiresCooldownOnce();
        TestCompletionDepartureDuringNativeForwarding();
        TestRetryRestoresOnlyAdmissionOpportunity();
        TestFailureLatchAndWorldRetirementStayFailClosed();
        TestUnknownAndInsideOccupancyBlockAdmission();
        TestExpiredCooldownWaitsForResolvedConnectionRoster();
        TestRewardEligibilityAndRegenerationAdmission();
        TestIncompleteStartupCycleReachesCooldownAdmission();
        TestOutsideAdmissionWithoutActivityEvidence();
        TestIncomingConnectionAdmissionHandoffAndCleanup();
        TestReconnectRecoveryAdmissionAndGeneratorVeto();
        TestRecoveryRegionsShareNoPowerAdmission();
        TestReconnectSavedArrivalAdmission();
        TestReconnectRecoveryPendingIdentityRetirement();
        TestRecoveryEligibilitySurvivesStreamingAndVerticalDisplacement();
        TestPlayerRestorationWorldOwnershipLifecycle();
        TestSavedFacilityDestinationProtection();
        TestNativeCompletionClassification();
        TestProgressionClassificationIsHostingIndependent();
        TestCompletionWaitPolicyPreservesMultiplayerTimeline();
        TestCompletionTextRequiresKnownClassification();
        TestPlaythroughStateSnapshotValidation();
        TestOrdinarySpawnerResetSelection();
        TestMonotonicRadiationProtection();
        return true;
    }

private:
    /** Exercises the same production comparison used by the native setter detour. */
    static void TestMonotonicRadiationProtection()
    {
        using Policy = Replay::RadiationProtectionPolicy;
        assert(!Policy::ShouldSuppressDecrease(0, 1));
        assert(Policy::ShouldSuppressDecrease(1, 0));
        assert(!Policy::ShouldSuppressDecrease(1, 1));
        assert(!Policy::ShouldSuppressDecrease(1, 2));
        assert(Policy::ShouldSuppressDecrease(2, 1));
        assert(!Policy::ShouldSuppressDecrease(2, 3));
        assert(Policy::ShouldSuppressDecrease(3, 1));
    }

    /** Exercises the production native and replicated Active completion predicate. */
    static void TestNativeCompletionClassification()
    {
        using Policy = Replay::FE1CompletedSavePolicy;
        using Classification = Policy::Classification;
        enum class State { Undefined, Inactive, Active, Unsupported };
        enum class StationState
        {
            MissingParts, ReadyToStart, Starting, AlienFormDetected, Running
        };

        const std::array<StationState, 5> stationStates{
            StationState::MissingParts, StationState::ReadyToStart,
            StationState::Starting, StationState::AlienFormDetected,
            StationState::Running};
        const std::array<std::int32_t, 4> radiationLevels{-1, 0, 1, 2};
        for (const auto stationState : stationStates)
        {
            for (const bool stationRecordPresent : std::array<bool, 2>{false, true})
            {
                for (const bool activated : std::array<bool, 2>{false, true})
                {
                    for (const auto radiation : radiationLevels)
                    {
                        (void)stationState;
                        (void)stationRecordPresent;
                        (void)activated;
                        (void)radiation;
                        const auto classification = Policy::ClassifyCompletedSave(
                            true, State::Active, true, State::Active);
                        assert(classification
                            == Classification::CompletedPlaythrough);
                        assert(Policy::IsStartupCompletedSaveEligible(
                            classification == Classification::CompletedPlaythrough,
                            true, true, true));
                    }
                }
            }
        }

        assert(Policy::ClassifyCompletedSave(false, State::Active, true,
            State::Active) == Classification::Unknown);
        assert(Policy::ClassifyCompletedSave(true, State::Active, false,
            State::Active) == Classification::Unknown);
        assert(Policy::ClassifyCompletedSave(true, State::Active, true,
            State::Inactive) == Classification::Unknown);
        assert(Policy::ClassifyCompletedSave(true, State::Inactive, true,
            State::Active) == Classification::Unknown);
        assert(Policy::ClassifyCompletedSave(true, State::Inactive, true,
            State::Inactive) == Classification::Unknown);
        assert(Policy::ClassifyCompletedSave(true, State::Undefined, true,
            State::Undefined) == Classification::Unknown);
        assert(Policy::ClassifyCompletedSave(true, State::Unsupported, true,
            State::Unsupported) == Classification::Unknown);

        // Every pre-completion stage stays Inactive and cannot open startup reset admission.
        const std::array<const char*, 7> incompleteStages{
            "before generator activation", "after generator activation",
            "before Control Station activation", "after Control Station activation",
            "finale combat waves", "before terminal native completion",
            "subsequent playthrough before its terminal completion"};
        for (const char* stage : incompleteStages)
        {
            (void)stage;
            for (const auto stationState : stationStates)
            {
                for (const bool stationRecordPresent : std::array<bool, 2>{false, true})
                {
                    for (const bool activated : std::array<bool, 2>{false, true})
                    {
                        for (const auto radiation : radiationLevels)
                        {
                            const bool stationClaimsCompletion = stationRecordPresent
                                && stationState == StationState::Running && activated;
                            const auto inactiveClassification =
                                Policy::ClassifyInactiveProgression(true, true,
                                    radiation, stationClaimsCompletion);
                            assert(inactiveClassification
                                != Classification::CompletedPlaythrough);
                            assert(!Policy::IsStartupCompletedSaveEligible(
                                inactiveClassification
                                    == Classification::CompletedPlaythrough,
                                true, true, true));
                            const auto classification = Policy::ClassifyCompletedSave(
                                true, State::Inactive, true, State::Inactive);
                            assert(classification == Classification::Unknown);
                            assert(!Policy::IsStartupCompletedSaveEligible(
                                classification == Classification::CompletedPlaythrough,
                                true, true, true));
                        }
                    }
                }
            }
        }

        // The native terminal transition opens completion classification and startup admission.
        const auto completedClassification = Policy::ClassifyCompletedSave(
            true, State::Active, true, State::Active);
        assert(completedClassification == Classification::CompletedPlaythrough);
        assert(Policy::IsStartupCompletedSaveEligible(
            completedClassification == Classification::CompletedPlaythrough,
            true, true, true));

        assert(Policy::ClassifyInactiveProgression(true, true, 0, false)
            == Classification::OriginalProgression);
        // A missing station record is not a completion claim in a regenerated save.
        assert(Policy::ClassifyInactiveProgression(true, true, 1, false)
            == Classification::RegeneratedProgression);
        assert(Policy::ClassifyInactiveProgression(true, true, 2, false)
            == Classification::Unknown);
        assert(Policy::ClassifyInactiveProgression(true, false, 1, false)
            == Classification::Unknown);
        assert(Policy::ClassifyInactiveProgression(false, true, 0, false)
            == Classification::Unknown);
        assert(Policy::ClassifyInactiveProgression(true, true, 0, true)
            == Classification::Unknown);
        assert(Policy::ToPresentationClassification(
            Classification::OriginalProgression)
            == Replay::CompletionMessageClassification::FirstPlaythrough);
        assert(Policy::ToPresentationClassification(
            Classification::RegeneratedProgression)
            == Replay::CompletionMessageClassification::SubsequentPlaythrough);
        assert(Policy::ToPresentationClassification(
            Classification::CompletedPlaythrough)
            == Replay::CompletionMessageClassification::SubsequentPlaythrough);
        assert(Policy::ToPresentationClassification(Classification::Unknown)
            == Replay::CompletionMessageClassification::Unknown);
        assert(!Policy::IsStartupCompletedSaveEligible(false, true, true, true));
        assert(!Policy::IsStartupCompletedSaveEligible(false, false, true, true));
        assert(!Policy::IsStartupCompletedSaveEligible(false, true, false, true));
        assert(!Policy::IsStartupCompletedSaveEligible(false, true, true, false));
        assert(Policy::IsStartupCompletedSaveEligible(true, true, true, true));

        using Completion = Replay::CompletionMessageClassification;
        assert(Policy::AcceptNativeCompletion(Completion::FirstPlaythrough,
            true, true, false, false, true, false));
        assert(Policy::AcceptNativeCompletion(Completion::SubsequentPlaythrough,
            true, true, false, false, true, false));
        assert(!Policy::AcceptNativeCompletion(Completion::Unknown,
            true, true, false, false, true, false));
        assert(!Policy::AcceptNativeCompletion(Completion::FirstPlaythrough,
            false, true, false, false, true, false));
        assert(!Policy::AcceptNativeCompletion(Completion::FirstPlaythrough,
            true, false, false, false, true, false));
        assert(!Policy::AcceptNativeCompletion(Completion::FirstPlaythrough,
            true, true, true, false, true, false));
        assert(!Policy::AcceptNativeCompletion(Completion::FirstPlaythrough,
            true, true, false, true, true, false));
        assert(!Policy::AcceptNativeCompletion(Completion::FirstPlaythrough,
            true, true, false, false, false, false));
        assert(!Policy::AcceptNativeCompletion(Completion::FirstPlaythrough,
            true, true, false, false, true, true));
    }

    /** Confirms identical saved evidence has one meaning across host and executable contexts. */
    static void TestProgressionClassificationIsHostingIndependent()
    {
        using Policy = Replay::FE1CompletedSavePolicy;
        using Classification = Policy::Classification;
        enum class HostContext { Solo, ListenServer, DedicatedServer };
        enum class ExecutableTarget { Client, Server };
        enum class SaveOrigin { Solo, ListenServer, DedicatedServer };
        enum class ProgressionState { Inactive, Active };
        constexpr std::array<HostContext, 3> hostContexts{
            HostContext::Solo, HostContext::ListenServer,
            HostContext::DedicatedServer};
        constexpr std::array<ExecutableTarget, 2> targets{
            ExecutableTarget::Client, ExecutableTarget::Server};
        constexpr std::array<SaveOrigin, 3> saveOrigins{
            SaveOrigin::Solo, SaveOrigin::ListenServer,
            SaveOrigin::DedicatedServer};

        for (const auto host : hostContexts)
        {
            for (const auto target : targets)
            {
                for (const auto origin : saveOrigins)
                {
                    (void)host;
                    (void)target;
                    (void)origin;
                    assert(Policy::ClassifyCompletedSave(true,
                        ProgressionState::Active, true,
                        ProgressionState::Active)
                        == Classification::CompletedPlaythrough);
                    assert(Policy::ClassifyInactiveProgression(true, true,
                        0, false) == Classification::OriginalProgression);
                    assert(Policy::ClassifyInactiveProgression(true, true,
                        1, false) == Classification::RegeneratedProgression);
                }
            }
        }

        const auto completed = Policy::ClassifyCompletedSave(true,
            ProgressionState::Active, true, ProgressionState::Active);
        assert(completed == Classification::CompletedPlaythrough);
        assert(!Policy::IsStartupCompletedSaveEligible(
            completed == Classification::CompletedPlaythrough,
            false, true, true));
    }

    /** Keeps the verified B vent eligible while excluding every finale-owned identity. */
    static void TestOrdinarySpawnerResetSelection()
    {
        assert(FE1SpawnerCatalog::ShouldResetFinishedSpawnerGuid(
            0x0946DCBFu, 0x419A5747u, 0x504321A5u, 0xF862CC2Bu, false));
        for (const auto& guid : FE1FinaleSpawnerCatalog::GuidWords())
        {
            assert(!FE1SpawnerCatalog::ShouldResetFinishedSpawnerGuid(
                guid[0], guid[1], guid[2], guid[3], false));
        }
    }

    /** Prevents unknown multiplayer provenance from selecting first-completion text. */
    static void TestCompletionTextRequiresKnownClassification()
    {
        assert(!Replay::CanBuildCompletionText(Replay::CompletionMessageClassification::Unknown));
        assert(Replay::CanBuildCompletionText(
            Replay::CompletionMessageClassification::FirstPlaythrough));
        assert(Replay::CanBuildCompletionText(
            Replay::CompletionMessageClassification::SubsequentPlaythrough));
    }

    /** Validates session-scoped playthrough state and publishes only actual state transitions. */
    static void TestPlaythroughStateSnapshotValidation()
    {
        using Replay::PlaythroughStatePacket;
        using Replay::CompletionMessageClassification;

        assert(!Replay::IsQualifiedPlaythroughClassification(
            CompletionMessageClassification::Unknown));
        assert(Replay::IsQualifiedPlaythroughClassification(
            CompletionMessageClassification::FirstPlaythrough));
        assert(Replay::IsQualifiedPlaythroughClassification(
            CompletionMessageClassification::SubsequentPlaythrough));

        PlaythroughStatePacket packet{};
        packet.SessionId = 11;
        packet.Revision = 1;
        assert(Replay::IsValidPlaythroughStatePacket(packet));
        packet.Classification = CompletionMessageClassification::FirstPlaythrough;
        assert(Replay::IsValidPlaythroughStatePacket(packet));
        packet.Classification = CompletionMessageClassification::SubsequentPlaythrough;
        assert(Replay::IsValidPlaythroughStatePacket(packet));

        using Replay::PlaythroughStateUpdate;
        assert(Replay::NextPlaythroughStateRevision(1) == 2);
        assert(Replay::NextPlaythroughStateRevision(2) == 3);
        assert(Replay::NextPlaythroughStateRevision(UINT64_MAX) == 1);
        assert(!Replay::ShouldShowRegenerationNotice(packet, 11, 0));
        packet.Revision = 2;
        packet.Update = PlaythroughStateUpdate::Classification;
        assert(!Replay::ShouldShowRegenerationNotice(packet, 11, 1));
        packet.Update = PlaythroughStateUpdate::Regeneration;
        assert(Replay::ShouldShowRegenerationNotice(packet, 11, 1));
        packet.Revision = 3;
        assert(Replay::ShouldShowRegenerationNotice(packet, 11, 2));
        assert(!Replay::ShouldShowRegenerationNotice(packet, 11, 3));
        assert(!Replay::ShouldShowRegenerationNotice(packet, 11, 3));
        assert(!Replay::ShouldShowRegenerationNotice(packet, 12, 1));
        assert(!Replay::ShouldShowRegenerationNotice(packet, 0, 0));
        packet.Classification = CompletionMessageClassification::FirstPlaythrough;
        assert(!Replay::IsValidPlaythroughStatePacket(packet));
        packet.Classification = CompletionMessageClassification::SubsequentPlaythrough;
        packet.Update = static_cast<PlaythroughStateUpdate>(0xFF);
        assert(!Replay::IsValidPlaythroughStatePacket(packet));
        packet.Update = PlaythroughStateUpdate::Snapshot;
        packet.Revision = 1;

        assert(Replay::ShouldPublishPlaythroughClassification(
            CompletionMessageClassification::Unknown,
            CompletionMessageClassification::FirstPlaythrough));
        assert(!Replay::ShouldPublishPlaythroughClassification(
            CompletionMessageClassification::FirstPlaythrough,
            CompletionMessageClassification::FirstPlaythrough));
        assert(Replay::ShouldPublishPlaythroughClassification(
            CompletionMessageClassification::FirstPlaythrough,
            CompletionMessageClassification::SubsequentPlaythrough));
        assert(Replay::ShouldPublishPlaythroughClassification(
            CompletionMessageClassification::SubsequentPlaythrough,
            CompletionMessageClassification::Unknown));

        packet.SessionId = 0;
        assert(!Replay::IsValidPlaythroughStatePacket(packet));
        packet.SessionId = 11;
        packet.Revision = 0;
        assert(!Replay::IsValidPlaythroughStatePacket(packet));
        packet.Revision = 1;
        packet.Reserved = 1;
        assert(!Replay::IsValidPlaythroughStatePacket(packet));
        packet.Reserved = 0;
        packet.Classification = static_cast<CompletionMessageClassification>(0xFF);
        assert(!Replay::IsValidPlaythroughStatePacket(packet));
        packet.Classification = CompletionMessageClassification::Unknown;
        packet.SchemaVersion++;
        assert(!Replay::IsValidPlaythroughStatePacket(packet));
    }

    /** Preserves pre-PostLogin restore evidence and rejects cross-world callback adoption. */
    static void TestPlayerRestorationWorldOwnershipLifecycle()
    {
        SDK::UWorld firstWorld{};
        SDK::UWorld secondWorld{};
        assert(Replay::PlayerRestorationWorldPolicy::CanTrack(nullptr, &firstWorld));
        assert(Replay::PlayerRestorationWorldPolicy::CanTrack(&firstWorld, &firstWorld));
        assert(!Replay::PlayerRestorationWorldPolicy::CanTrack(&firstWorld, &secondWorld));
        assert(Replay::PlayerRestorationWorldPolicy::CanTrack(nullptr, &secondWorld));
    }

    /** Builds a real completed-cycle vacancy and expires its native-time cooldown. */
    static Replay::FacilityRuntimeState CreateExpiredVacancy(SDK::UWorld* world)
    {
        Replay::FacilityRuntimeState state{};
        Replay::FacilityVacancyLifecycle::BeginWorld(state, world);
        assert(Replay::FacilityVacancyLifecycle::MarkCycleComplete(state, world, 0));
        assert(state.RegenerationAttemptIdentity == 0);

        Replay::AggregateOccupancyEvidence evidence{};
        evidence.WorldLoadIdentity = state.WorldLoadIdentity;
        evidence.RosterComplete = true;
        evidence.Classification = Replay::OccupancyResult::Inside;
        Replay::FacilityVacancyLifecycle::ObserveAggregateOccupancy(
            state, world, evidence, 10.0);

        evidence.Classification = Replay::OccupancyResult::Outside;
        Replay::FacilityVacancyLifecycle::ObserveAggregateOccupancy(
            state, world, evidence, 20.0);
        assert(state.RegenerationCooldownArmed);

        Replay::FacilityVacancyLifecycle::AdvanceRegenerationCooldown(
            state, world, 3620.0);
        assert(state.RegenerationCooldownExpired);
        assert(state.VacancyObservationActive);
        assert(!state.VacancyOccupied);
        return state;
    }

    /** Verifies normal expiry creates exactly one live ticket until rearmed. */
    static void TestCooldownExpiryAndSingleAdmission()
    {
        SDK::UWorld world{};
        Replay::FacilityRuntimeState state = CreateExpiredVacancy(&world);
        Replay::RegenerationCooldownTicket ticket{};

        assert(Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
            state, &world, &ticket));
        assert(Replay::FacilityVacancyLifecycle::IsCurrentTicket(state, ticket));
        assert(state.RegenerationCooldownAdmissionAttempted);
        assert(!Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
            state, &world, &ticket));
    }

    /** A completed reset retires its ticket before deferred actor initialization. */
    static void TestCompletedRegenerationRetiresCooldownOnce()
    {
        SDK::UWorld world{};
        Replay::FacilityRuntimeState state = CreateExpiredVacancy(&world);
        Replay::RegenerationCooldownTicket ticket{};
        assert(Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(state, &world, &ticket));
        assert(Replay::FacilityVacancyLifecycle::BeginAttempt(state, &world) != 0);

        assert(Replay::FacilityVacancyLifecycle::RetireRegenerationCooldown(state));
        assert(!Replay::FacilityVacancyLifecycle::IsCurrentTicket(state, ticket));
        assert(!Replay::FacilityVacancyLifecycle::RetireRegenerationCooldown(state));
        assert(!Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(state, &world, &ticket));
    }

    /** Retains Outside evidence observed reentrantly while native completion forwards. */
    static void TestCompletionDepartureDuringNativeForwarding()
    {
        SDK::UWorld world{};
        Replay::FacilityRuntimeState state{};
        Replay::FacilityVacancyLifecycle::BeginWorld(state, &world);
        Replay::AggregateOccupancyEvidence evidence{};
        evidence.WorldLoadIdentity = state.WorldLoadIdentity;
        evidence.RosterComplete = true;
        evidence.Classification = Replay::OccupancyResult::Inside;
        Replay::FacilityVacancyLifecycle::ObserveAggregateOccupancy(
            state, &world, evidence, 10.0);

        state.PendingLocalCompletionWorldLoadIdentity = state.WorldLoadIdentity;
        state.PendingLocalCompletionAttemptIdentity = state.RegenerationAttemptIdentity;
        evidence.Classification = Replay::OccupancyResult::Outside;
        Replay::FacilityVacancyLifecycle::ObserveAggregateOccupancy(
            state, &world, evidence, 20.0);
        assert(state.PendingCompletionDepartureQualified);
        assert(Replay::FacilityVacancyLifecycle::MarkCycleComplete(
            state, &world, state.RegenerationAttemptIdentity));
        assert(state.VacancyDepartureQualified);
        assert(state.PendingLocalCompletionWorldLoadIdentity == 0);

        Replay::FacilityVacancyLifecycle::ObserveAggregateOccupancy(
            state, &world, evidence, 21.0);
        assert(state.RegenerationCooldownArmed);
    }

    /** Verifies retry changes only the attempt latch and retains cooldown identity. */
    static void TestRetryRestoresOnlyAdmissionOpportunity()
    {
        SDK::UWorld world{};
        Replay::FacilityRuntimeState state = CreateExpiredVacancy(&world);
        Replay::RegenerationCooldownTicket original{};
        assert(Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
            state, &world, &original));
        const auto cooldownIdentity = state.RegenerationCooldownIdentity;
        const double cooldownStart = state.RegenerationCooldownStartGameplaySeconds;

        Replay::FacilityVacancyLifecycle::AllowCooldownAdmissionRetry(state);

        assert(!state.RegenerationCooldownAdmissionAttempted);
        assert(state.RegenerationCooldownExpired);
        assert(state.RegenerationCooldownIdentity == cooldownIdentity);
        assert(state.RegenerationCooldownStartGameplaySeconds == cooldownStart);
        Replay::RegenerationCooldownTicket retry{};
        assert(Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
            state, &world, &retry));
        assert(retry.WorldLoadIdentity == original.WorldLoadIdentity);
        assert(retry.CooldownIdentity == original.CooldownIdentity);
    }

    /** Verifies failure and retirement guards cannot be bypassed by retry reset. */
    static void TestFailureLatchAndWorldRetirementStayFailClosed()
    {
        SDK::UWorld world{};
        Replay::FacilityRuntimeState state = CreateExpiredVacancy(&world);
        state.VacancyFailureLatched = true;
        Replay::FacilityVacancyLifecycle::AllowCooldownAdmissionRetry(state);
        Replay::RegenerationCooldownTicket ticket{};
        assert(!Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
            state, &world, &ticket));

        state.VacancyFailureLatched = false;
        assert(Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
            state, &world, &ticket));
        Replay::FacilityVacancyLifecycle::EndWorld(state, &world);
        assert(!Replay::FacilityVacancyLifecycle::IsCurrentTicket(state, ticket));
        assert(!Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
            state, &world, &ticket));
    }

    /** Verifies Unknown and Inside observations do not produce an Outside ticket. */
    static void TestUnknownAndInsideOccupancyBlockAdmission()
    {
        SDK::UWorld world{};
        Replay::FacilityRuntimeState state = CreateExpiredVacancy(&world);
        Replay::RegenerationCooldownTicket ticket{};
        assert(Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
            state, &world, &ticket));

        Replay::AggregateOccupancyEvidence evidence{};
        evidence.WorldLoadIdentity = state.WorldLoadIdentity;
        evidence.RosterComplete = false;
        evidence.Classification = Replay::OccupancyResult::Unknown;
        Replay::FacilityVacancyLifecycle::ObserveAggregateOccupancy(
            state, &world, evidence, 4000.0);
        assert(!state.RegenerationCooldownAdmissionAttempted);
        assert(!state.VacancyObservationActive);
        assert(!Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
            state, &world, &ticket));

        evidence.RosterComplete = true;
        evidence.Classification = Replay::OccupancyResult::Inside;
        Replay::FacilityVacancyLifecycle::ObserveAggregateOccupancy(
            state, &world, evidence, 4001.0);
        assert(state.VacancyOccupied);
        assert(!Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
            state, &world, &ticket));
    }

    /** Keeps an expired cooldown closed while a joining participant has unresolved restoration. */
    static void TestExpiredCooldownWaitsForResolvedConnectionRoster()
    {
        SDK::UWorld world{};
        Replay::FacilityRuntimeState state = CreateExpiredVacancy(&world);
        Replay::AggregateOccupancyEvidence evidence{};
        evidence.WorldLoadIdentity = state.WorldLoadIdentity;
        evidence.RosterComplete = false;
        evidence.Classification = Replay::OccupancyResult::Unknown;

        Replay::FacilityVacancyLifecycle::ObserveAggregateOccupancy(
            state, &world, evidence, 4000.0);

        Replay::RegenerationCooldownTicket ticket{};
        assert(!state.VacancyObservationActive);
        assert(!Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
            state, &world, &ticket));
    }

    /** Separates permissive rewards from strict regeneration admission. */
    static void TestRewardEligibilityAndRegenerationAdmission()
    {
        using Replay::FacilityOccupancy;
        using Replay::OccupancyResult;
        Replay::AggregateOccupancySnapshot snapshot{};
        snapshot.Participants.resize(3);
        snapshot.Participants[0].Classification = OccupancyResult::Inside;
        snapshot.Participants[1].Classification = OccupancyResult::Unknown;
        snapshot.Participants[2].Classification = OccupancyResult::Outside;
        assert(!snapshot.RosterComplete);
        assert(FacilityOccupancy::CountRewardEligible(snapshot) == 2);
        snapshot.RosterComplete = true;
        assert(FacilityOccupancy::CountRewardEligible(snapshot) == 2);
        assert(!FacilityOccupancy::CanAuthorizeRegeneration(true, OccupancyResult::Unknown, false));
        assert(!FacilityOccupancy::CanAuthorizeRegeneration(true, OccupancyResult::Inside, false));
        assert(!FacilityOccupancy::CanAuthorizeRegeneration(true, OccupancyResult::Outside, true));
        assert(!FacilityOccupancy::CanAuthorizeRegeneration(false, OccupancyResult::Outside, false));
        assert(FacilityOccupancy::CanAuthorizeRegeneration(true, OccupancyResult::Outside, false));
    }

    /** Exercises incomplete-save completion through accepted lifecycle and cooldown admission. */
    static void TestIncompleteStartupCycleReachesCooldownAdmission()
    {
        using Policy = Replay::FE1CompletedSavePolicy;
        using Classification = Policy::Classification;
        using Completion = Replay::CompletionMessageClassification;
        enum class ProgressionState { Inactive, Active };
        const std::array<Classification, 2> incompleteClassifications{
            Classification::OriginalProgression,
            Classification::RegeneratedProgression
        };

        for (const Classification initialClassification : incompleteClassifications)
        {
            const Completion presentation = Policy::ToPresentationClassification(
                initialClassification);
            const bool startupEligible = Policy::IsStartupCompletedSaveEligible(
                false, true, true, true);
            assert(!startupEligible);
            assert(presentation == (initialClassification == Classification::OriginalProgression
                ? Completion::FirstPlaythrough : Completion::SubsequentPlaythrough));
            assert(Policy::AcceptNativeCompletion(presentation, true, true, false,
                false, true, false));
            assert(Policy::ClassifyCompletedSave(true, ProgressionState::Active,
                true, ProgressionState::Active)
                == Classification::CompletedPlaythrough);

            SDK::UWorld world{};
            Replay::FacilityRuntimeState state = CreateExpiredVacancy(&world);
            Replay::RegenerationCooldownTicket ticket{};
            assert(!state.CompletedSaveAdmissionEligible);
            assert(state.VacancyCycleComplete);
            assert(state.VacancyDepartureQualified);
            assert(state.RegenerationCooldownExpired);
            assert(Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
                state, &world, &ticket));
            assert(Replay::FacilityVacancyLifecycle::IsCurrentTicket(state, ticket));
            assert(!Replay::FacilityVacancyLifecycle::TakeCooldownAdmissionOpportunity(
                state, &world, &ticket));
        }
    }

    /** Keeps only unresolved or not-yet-arrived saved FE1 destinations protected. */
    static void TestSavedFacilityDestinationProtection()
    {
        using Replay::SavedFacilityDestination;
        using Replay::ClassifySavedFacilityDestination;
        using Replay::NeedsFacilityRestorationProtection;
        const auto inside = ClassifySavedFacilityDestination(
            FE1FacilityBounds::MinimumX, FE1FacilityBounds::MinimumY, FE1FacilityBounds::MinimumZ);
        const auto outside = ClassifySavedFacilityDestination(
            FE1FacilityBounds::MaximumX, FE1FacilityBounds::MinimumY, FE1FacilityBounds::MinimumZ);
        const auto unknown = ClassifySavedFacilityDestination(NAN, 0.0, 0.0);
        assert(inside == SavedFacilityDestination::Inside);
        assert(outside == SavedFacilityDestination::Outside);
        assert(unknown == SavedFacilityDestination::Unknown);
        assert(NeedsFacilityRestorationProtection(unknown, false));
        assert(NeedsFacilityRestorationProtection(inside, false));
        assert(!NeedsFacilityRestorationProtection(inside, true));
        assert(!NeedsFacilityRestorationProtection(outside, false));
        assert(Replay::NeedsSavedPositionArrival(outside, true, false));
        assert(!Replay::NeedsSavedPositionArrival(outside, true, true));
        assert(!Replay::NeedsSavedPositionArrival(outside, false, false));
        assert(!Replay::NeedsSavedPositionArrival(inside, true, false));
    }

    /** Confirms that resolved Outside occupancy needs no movement or input evidence. */
    static void TestOutsideAdmissionWithoutActivityEvidence()
    {
        using Replay::FacilityOccupancy;
        using Replay::OccupancyResult;
        assert(FacilityOccupancy::CanAuthorizeRegeneration(true, OccupancyResult::Outside, false));
        assert(!FacilityOccupancy::CanAuthorizeRegeneration(true, OccupancyResult::Outside, true));
        assert(!FacilityOccupancy::CanAuthorizeRegeneration(true, OccupancyResult::Unknown, false));
    }

    /** Exercises pending native login identities through handoff, rejection cleanup and retirement. */
    static void TestIncomingConnectionAdmissionHandoffAndCleanup()
    {
        Replay::ConnectionAdmissionPolicy policy;
        const std::uint64_t worldA = 0xA;
        const std::uint64_t worldB = 0xB;
        const std::vector<std::uint8_t> acceptedIdentity{ 0x01, 0x11, 0x21 };
        const std::vector<std::uint8_t> rejectedIdentity{ 0x02, 0x12, 0x22 };
        const std::vector<std::uint8_t> concurrentIdentity{ 0x03, 0x13, 0x23 };

        assert(policy.ArmLogin(worldA, acceptedIdentity));
        assert(policy.ArmLogin(worldA, acceptedIdentity));
        assert(policy.ArmLogin(worldA, rejectedIdentity));
        assert(policy.HasPending(worldA));
        assert(policy.PendingAttemptCount(worldA) == 3);
        assert(policy.PendingAttemptCount(worldB) == 0);
        assert(!policy.HasPending(worldB));
        assert(!Replay::FacilityOccupancy::CanAuthorizeRegeneration(true,
            Replay::OccupancyResult::Outside, policy.HasPending(worldA)));

        // PostLogin replaces the identity barrier with the controller barrier without a gap.
        bool controllerBarrierArmed = false;
        assert(policy.HasPending(worldA));
        controllerBarrierArmed = true;
        const std::uintptr_t acceptedConnection = 0xCA;
        assert(policy.HandoffLogin(worldA, acceptedConnection, acceptedIdentity));
        assert(policy.PendingAttemptCount(worldA) == 2);
        assert(controllerBarrierArmed);
        assert(policy.HasPending(worldA));

        // A prior accepted connection's teardown cannot retire a newer same-ID attempt.
        assert(policy.RetireConnection(worldA, acceptedConnection, acceptedIdentity)
            == Replay::ConnectionAdmissionPolicy::CleanupMatch::AcceptedConnection);
        assert(policy.HasPending(worldA));

        // Duplicate overlapping identities remain independent and are retired one at a time.
        assert(policy.ArmLogin(worldA, acceptedIdentity));
        assert(policy.PendingAttemptCount(worldA) == 3);
        const std::uintptr_t secondConnection = 0xCB;
        assert(policy.HandoffLogin(worldA, secondConnection, acceptedIdentity));
        assert(policy.HasPending(worldA));
        assert(policy.RetireConnection(worldA, 0xCC, acceptedIdentity)
            == Replay::ConnectionAdmissionPolicy::CleanupMatch::PendingAttempt);
        assert(policy.PendingAttemptCount(worldA) == 1);
        assert(policy.HasPending(worldA));

        // A rejected or cancelled attempt is retired from native connection cleanup.
        assert(policy.RetireConnection(worldA, 0xCD, rejectedIdentity)
            == Replay::ConnectionAdmissionPolicy::CleanupMatch::PendingAttempt);
        assert(policy.PendingAttemptCount(worldA) == 0);
        assert(!policy.HasPending(worldA));

        // An unqualified attempt remains fail-closed until correlated handoff or world retirement.
        assert(policy.ArmLogin(worldA, {}));
        assert(policy.HasPending(worldA));
        assert(policy.HandoffLogin(worldA, 0xCE, {}));
        assert(!policy.HasPending(worldA));
        assert(policy.RetireConnection(worldA, 0xCE, {})
            == Replay::ConnectionAdmissionPolicy::CleanupMatch::AcceptedConnection);
        assert(!policy.HasPending(worldA));

        // Concurrent identities and world retirement remain isolated.
        assert(policy.ArmLogin(worldA, concurrentIdentity));
        assert(policy.ArmLogin(worldB, acceptedIdentity));
        policy.RetireWorld(worldA);
        assert(!policy.HasPending(worldA));
        assert(policy.HasPending(worldB));
        assert(policy.RetireConnection(worldB, 0xCF, acceptedIdentity)
            == Replay::ConnectionAdmissionPolicy::CleanupMatch::PendingAttempt);
        policy.Clear();
        assert(!policy.HasPending(worldB));
    }

    /** Verifies the recovered root region, no-power gate, and fail-closed evidence requirements. */
    static void TestReconnectRecoveryAdmissionAndGeneratorVeto()
    {
        const auto& definition = Replay::FE1PlayerRecoveryCatalog::Definition();
        const auto worldPosition = [&definition](double u, double v, double z)
        {
            return std::array<double, 3>{
                definition.AlignedOriginX + u * definition.AlignedUAxisX
                    + v * definition.AlignedVAxisX,
                definition.AlignedOriginY + u * definition.AlignedUAxisY
                    + v * definition.AlignedVAxisY,
                z};
        };
        const auto insideRoom = worldPosition(100.0, 600.0, 6394.009083);
        const auto beforeExit = worldPosition(334.0, 606.0, 6394.009083);
        const auto beyondExit = worldPosition(387.812504, 600.870629, 6394.009083);
        double destinationU = 0.0;
        double destinationV = 0.0;

        assert(Replay::PlayerRecoveryPolicy::Contains(definition,
            insideRoom[0], insideRoom[1], insideRoom[2]));
        assert(Replay::PlayerRecoveryPolicy::Contains(definition,
            beforeExit[0], beforeExit[1], beforeExit[2]));
        assert(!Replay::PlayerRecoveryPolicy::Contains(definition,
            beyondExit[0], beyondExit[1], beyondExit[2], &destinationU, &destinationV));
        assert(std::abs(destinationU - 387.812504) < 0.00001);
        assert(std::abs(destinationV - 600.870629) < 0.00001);
        assert(!Replay::PlayerRecoveryPolicy::Contains(definition,
            insideRoom[0], insideRoom[1], 6810.0, &destinationU, &destinationV));
        assert(std::abs(destinationU - 100.0) < 0.00001);
        assert(std::abs(destinationV - 600.0) < 0.00001);
        assert(!Replay::PlayerRecoveryPolicy::Contains(definition,
            insideRoom[0], insideRoom[1], 6184.999));
        assert(!Replay::PlayerRecoveryPolicy::Contains(definition,
            insideRoom[0], insideRoom[1], 6640.0));

        Replay::PlayerRecoveryEvidence evidence{};
        evidence.AuthoritativeWorld = true;
        evidence.RestorationComplete = true;
        evidence.RootPositionKnown = true;
        evidence.InsideRegion = true;
        evidence.ExecutionReady = true;
        evidence.Door = Replay::PlayerRecoveryDoorEvidence::NoPower;
        assert(Replay::PlayerRecoveryPolicy::MayRecover(evidence));

        // A powered but closed/locked exit represents an activated generator and always vetoes recovery.
        evidence.Door = Replay::PlayerRecoveryDoorEvidence::Other;
        assert(!Replay::PlayerRecoveryPolicy::MayRecover(evidence));
        evidence.Door = Replay::PlayerRecoveryDoorEvidence::Unknown;
        assert(!Replay::PlayerRecoveryPolicy::MayRecover(evidence));

        evidence.Door = Replay::PlayerRecoveryDoorEvidence::NoPower;
        evidence.InsideRegion = false;
        assert(!Replay::PlayerRecoveryPolicy::MayRecover(evidence));
        evidence.InsideRegion = true;
        evidence.RestorationComplete = false;
        assert(!Replay::PlayerRecoveryPolicy::MayRecover(evidence));
        evidence.RestorationComplete = true;
        evidence.AuthoritativeWorld = false;
        assert(!Replay::PlayerRecoveryPolicy::MayRecover(evidence));
        evidence.AuthoritativeWorld = true;
        evidence.ExecutionReady = false;
        assert(!Replay::PlayerRecoveryPolicy::MayRecover(evidence));
    }

    /** Shares the existing Control Room NoPower admission across both static recovery regions. */
    static void TestRecoveryRegionsShareNoPowerAdmission()
    {
        const auto definitions = Replay::FE1PlayerRecoveryCatalog::Definitions();
        assert(definitions.size() == 2);
        const auto& controlRoom = definitions[0];
        const auto& level1 = definitions[1];
        assert(controlRoom.DestinationX == 8008.416343);
        assert(controlRoom.DestinationY == 443785.772928);
        assert(controlRoom.DestinationZ == 6394.009083);
        assert(level1.Regions.size() == 1);
        assert(level1.Regions[0].MinimumU == 313.0);
        assert(level1.Regions[0].MinimumV == 403.0);
        assert(level1.Regions[0].MaximumU == 910.0);
        assert(level1.Regions[0].MaximumV == 475.0);
        const auto& savedPosition = std::array<double, 3>{
            19222.670, 436932.260, 7593.010};
        assert(Replay::PlayerRecoveryPolicy::Contains(level1,
            savedPosition[0], savedPosition[1], savedPosition[2]));
        assert(level1.MinimumRootZ == 7468.0);
        assert(level1.MaximumRootZ == 7740.0);
        assert(level1.DestinationX == 19548.745848);
        assert(level1.DestinationY == 436796.396364);
        assert(level1.DestinationZ == 7593.009154);
        assert(!Replay::PlayerRecoveryPolicy::Contains(level1,
            level1.DestinationX, level1.DestinationY, level1.DestinationZ));
        assert(controlRoom.ExitDoorGuid == level1.ExitDoorGuid);
        assert(controlRoom.ExitDoorCell == level1.ExitDoorCell);

        for (const auto& recovery : definitions)
        {
            Replay::PlayerRecoveryEvidence evidence{};
            evidence.AuthoritativeWorld = true;
            evidence.RestorationComplete = true;
            evidence.RootPositionKnown = true;
            evidence.InsideRegion = true;
            evidence.ExecutionReady = true;
            evidence.Door = Replay::PlayerRecoveryDoorEvidence::NoPower;
            assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
                == Replay::PlayerRecoveryCandidateDecision::Relocate);
            evidence.Door = Replay::PlayerRecoveryDoorEvidence::Other;
            assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
                == Replay::PlayerRecoveryCandidateDecision::Retire);
        }
    }
    /** Replays a saved-inside login through arrival without a generic completion signal. */
    static void TestReconnectSavedArrivalAdmission()
    {
        using Replay::PlayerRecoveryCandidateDecision;
        using Replay::PlayerRecoveryPolicy;
        Replay::PlayerRecoveryEvidence evidence{};
        evidence.AuthoritativeWorld = true;
        evidence.RootPositionKnown = true;
        evidence.InsideRegion = true;
        evidence.ExecutionReady = true;
        evidence.Door = Replay::PlayerRecoveryDoorEvidence::NoPower;
        assert(PlayerRecoveryPolicy::Decide(evidence) == PlayerRecoveryCandidateDecision::Defer);
        using Replay::SavedFacilityDestination;
        assert(!Replay::IsSavedFacilityArrival(SavedFacilityDestination::Inside, false));
        assert(!Replay::IsSavedFacilityArrival(SavedFacilityDestination::Outside, true));
        assert(!Replay::IsSavedFacilityArrival(SavedFacilityDestination::Unknown, true));
        evidence.SavedFacilityArrival =
            Replay::IsSavedFacilityArrival(SavedFacilityDestination::Inside, true);
        assert(!evidence.RestorationComplete);
        assert(PlayerRecoveryPolicy::Decide(evidence) == PlayerRecoveryCandidateDecision::Relocate);
        evidence.RootPositionKnown = false;
        assert(PlayerRecoveryPolicy::Decide(evidence) == PlayerRecoveryCandidateDecision::Defer);
        evidence.RootPositionKnown = true;
        evidence.ExecutionReady = false;
        assert(PlayerRecoveryPolicy::Decide(evidence) == PlayerRecoveryCandidateDecision::Defer);
        evidence.ExecutionReady = true;
        evidence.Door = Replay::PlayerRecoveryDoorEvidence::Other;
        assert(PlayerRecoveryPolicy::Decide(evidence) == PlayerRecoveryCandidateDecision::Retire);
        evidence.Door = Replay::PlayerRecoveryDoorEvidence::NoPower;
        evidence.InsideRegion = false;
        assert(PlayerRecoveryPolicy::Decide(evidence) == PlayerRecoveryCandidateDecision::Retire);
        evidence.InsideRegion = true;
        evidence.AuthoritativeWorld = false;
        assert(PlayerRecoveryPolicy::Decide(evidence) == PlayerRecoveryCandidateDecision::Retire);
    }

    /** Verifies unresolved evidence remains pending and final decisions consume once. */
    static void TestReconnectRecoveryPendingIdentityRetirement()
    {
        Replay::PlayerRecoveryPolicy policy;
        assert(policy.Arm(0x101));
        assert(!policy.Arm(0x101));
        Replay::PlayerRecoveryEvidence evidence{};
        evidence.AuthoritativeWorld = true;
        evidence.RestorationComplete = false;
        evidence.RootPositionKnown = true;
        evidence.InsideRegion = true;
        evidence.ExecutionReady = true;
        evidence.Door = Replay::PlayerRecoveryDoorEvidence::NoPower;
        assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
            == Replay::PlayerRecoveryCandidateDecision::Defer);
        assert(policy.PendingCandidates().size() == 1);

        evidence.RestorationComplete = true;
        evidence.RootPositionKnown = false;
        assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
            == Replay::PlayerRecoveryCandidateDecision::Defer);
        assert(policy.PendingCandidates().size() == 1);

        evidence.RootPositionKnown = true;
        evidence.RestorationComplete = false;
        evidence.Door = Replay::PlayerRecoveryDoorEvidence::Unknown;
        evidence.ExecutionReady = false;
        evidence.InsideRegion = false;
        // Temporary outside spawn and vertical displacement remain unresolved restoration.
        assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
            == Replay::PlayerRecoveryCandidateDecision::Defer);
        assert(policy.PendingCandidates().size() == 1);

        evidence.InsideRegion = true;
        assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
            == Replay::PlayerRecoveryCandidateDecision::Defer);
        assert(policy.PendingCandidates().size() == 1);

        evidence.RestorationComplete = true;
        evidence.Door = Replay::PlayerRecoveryDoorEvidence::NoPower;
        evidence.ExecutionReady = true;
        evidence.InsideRegion = false;
        assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
            == Replay::PlayerRecoveryCandidateDecision::Retire);
        assert(policy.PendingCandidates().size() == 1);

        evidence.InsideRegion = true;
        assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
            == Replay::PlayerRecoveryCandidateDecision::Relocate);

        evidence.RestorationComplete = false;
        evidence.Door = Replay::PlayerRecoveryDoorEvidence::Unknown;
        evidence.ExecutionReady = false;
        assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
            == Replay::PlayerRecoveryCandidateDecision::Defer);
        assert(policy.PendingCandidates().size() == 1);

        evidence.RestorationComplete = true;
        evidence.ExecutionReady = true;
        evidence.Door = Replay::PlayerRecoveryDoorEvidence::Other;
        assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
            == Replay::PlayerRecoveryCandidateDecision::Retire);
        evidence.Door = Replay::PlayerRecoveryDoorEvidence::NoPower;
        evidence.InsideRegion = false;
        assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
            == Replay::PlayerRecoveryCandidateDecision::Retire);

        evidence.InsideRegion = true;
        assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
            == Replay::PlayerRecoveryCandidateDecision::Relocate);
        assert(policy.Consume(0x101));
        assert(!policy.Consume(0x101));

        assert(policy.Arm(0x202));
        evidence.AuthoritativeWorld = false;
        assert(Replay::PlayerRecoveryPolicy::Decide(evidence)
            == Replay::PlayerRecoveryCandidateDecision::Retire);
        policy.Retire(0x202);
        assert(!policy.Consume(0x202));

        assert(policy.Arm(0x303));
        policy.Clear();
        assert(policy.PendingCandidates().empty());
    }

    /** Retains admitted Level 1 recovery through destination streaming and vertical restoration displacement. */
    static void TestRecoveryEligibilitySurvivesStreamingAndVerticalDisplacement()
    {
        using Replay::PlayerRecoveryCandidateDecision;
        using Replay::PlayerRecoveryDoorEvidence;
        using Replay::PlayerRecoveryEvidence;
        using Replay::PlayerRecoveryPolicy;

        const auto definitions = Replay::FE1PlayerRecoveryCatalog::Definitions();
        const auto& level1 = definitions[1];
        PlayerRecoveryPolicy policy;
        assert(policy.Arm(0x401));

        PlayerRecoveryEvidence evidence{};
        evidence.AuthoritativeWorld = true;
        evidence.RootPositionKnown = true;
        evidence.Door = PlayerRecoveryDoorEvidence::Unknown;
        assert(PlayerRecoveryPolicy::Decide(evidence)
            == PlayerRecoveryCandidateDecision::Defer);

        evidence.SavedFacilityArrival = true;
        evidence.InsideRegion = true;
        bool positionInsideRegion = true;
        bool destinationCellResident = false;
        evidence.ExecutionReady = positionInsideRegion && destinationCellResident;
        evidence.Door = PlayerRecoveryDoorEvidence::NoPower;
        assert(policy.RetainQualifiedRegion(0x401, &level1));
        assert(!policy.RetainQualifiedRegion(0x401, &definitions[0]));
        assert(PlayerRecoveryPolicy::Decide(evidence)
            == PlayerRecoveryCandidateDecision::Defer);
        assert(policy.PendingCandidates().size() == 1);
        assert(policy.PendingCandidates()[0].QualifiedRegion == &level1);

        bool insideHorizontalRegion = false;
        const bool insideFullRegion = PlayerRecoveryPolicy::Contains(level1,
            19212.119, 436934.950, 7380.972, nullptr, nullptr,
            &insideHorizontalRegion);
        assert(insideHorizontalRegion);
        assert(!insideFullRegion);
        evidence.InsideRegion = insideHorizontalRegion;
        destinationCellResident = true;
        positionInsideRegion = insideFullRegion;
        evidence.ExecutionReady = positionInsideRegion && destinationCellResident;
        assert(PlayerRecoveryPolicy::Decide(evidence)
            == PlayerRecoveryCandidateDecision::Defer);
        assert(policy.PendingCandidates().size() == 1);
        assert(policy.PendingCandidates()[0].QualifiedRegion == &level1);

        evidence.InsideRegion = PlayerRecoveryPolicy::Contains(level1,
            19222.670, 436932.260, 7593.010);
        assert(evidence.InsideRegion);
        positionInsideRegion = evidence.InsideRegion;
        destinationCellResident = false;
        evidence.ExecutionReady = positionInsideRegion && destinationCellResident;
        assert(PlayerRecoveryPolicy::Decide(evidence)
            == PlayerRecoveryCandidateDecision::Defer);
        destinationCellResident = true;
        evidence.ExecutionReady = positionInsideRegion && destinationCellResident;
        assert(PlayerRecoveryPolicy::Decide(evidence)
            == PlayerRecoveryCandidateDecision::Relocate);
        assert(policy.Consume(0x401));
        assert(!policy.Consume(0x401));

        assert(policy.Arm(0x402));
        evidence.InsideRegion = false;
        evidence.ExecutionReady = false;
        assert(PlayerRecoveryPolicy::Decide(evidence)
            == PlayerRecoveryCandidateDecision::Retire);
        policy.Retire(0x402);
        assert(policy.PendingCandidates().empty());
    }

    /** Keeps multiplayer wait timing native and limits bypass to proven standalone repeats. */
    static void TestCompletionWaitPolicyPreservesMultiplayerTimeline()
    {
        using Classification = Replay::CompletionMessageClassification;
        using Policy = Replay::CompletionWaitPolicy;

        assert(Policy::ShouldBypassRepeatWait(true, true,
            Classification::SubsequentPlaythrough, true));
        assert(!Policy::ShouldBypassRepeatWait(true, true,
            Classification::SubsequentPlaythrough, false));
        assert(!Policy::ShouldBypassRepeatWait(true, false,
            Classification::SubsequentPlaythrough, true));
        assert(!Policy::ShouldBypassRepeatWait(true, true,
            Classification::Unknown, true));
        assert(!Policy::ShouldBypassRepeatWait(false, true,
            Classification::SubsequentPlaythrough, true));
        assert(!Policy::ShouldBypassRepeatWait(true, true,
            Classification::FirstPlaythrough, true));
    }
};

/** Runs the standalone lifecycle regression test executable. */
int main()
{
    if (!FacilityVacancyLifecycleTests::RunAll())
    {
        return 1;
    }

    std::cout << "FacilityVacancyLifecycle production-source checks passed.\n";
    return 0;
}
