/** Directly exercises facility vacancy lifecycle transitions without SDK or game dependencies. */
#include "Services/Facility/FacilityOccupancy.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include "Services/Facility/FacilityVacancyLifecycle.h"

#include <cassert>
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
        TestRetryRestoresOnlyAdmissionOpportunity();
        TestFailureLatchAndWorldRetirementStayFailClosed();
        TestUnknownAndInsideOccupancyBlockAdmission();
        return true;
    }

private:
    /** Builds a real completed-cycle vacancy and expires its native-time cooldown. */
    static Replay::FacilityRuntimeState CreateExpiredVacancy(SDK::UWorld* world)
    {
        Replay::FacilityRuntimeState state{};
        Replay::FacilityVacancyLifecycle::BeginWorld(state, world);
        assert(Replay::FacilityVacancyLifecycle::MarkCycleComplete(state, world, 0));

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
