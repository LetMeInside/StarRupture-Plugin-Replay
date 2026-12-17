/** Samples authoritative aggregate FE1 occupancy and native gameplay time. */
#include "FE1VacancyOccupancyProvider.h"

#include "FE1Facility.h"
#include "FE1Progression.h"
#include "Native/NativeApi.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityOccupancy.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include "Services/Facility/FacilityVacancyLifecycle.h"
#include "Services/GameplayAuthorityService.h"
#include "Services/Gameplay/PlayerRecoveryService.h"
#include "Services/Gameplay/PlayerRestorationService.h"
#include "Services/Diagnostics/DebugPerformanceInstrumentation.h"
#include "plugin.h"
#include "plugin_helpers.h"
#include <cmath>

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
IPluginSelf* FE1VacancyOccupancyProvider::_self = nullptr;
SDK::UWorld* FE1VacancyOccupancyProvider::_readyWorld = nullptr;
std::uint64_t FE1VacancyOccupancyProvider::_readyWorldLoadIdentity = 0;
std::vector<FE1VacancyOccupancyProvider::ParticipantIdentity>
    FE1VacancyOccupancyProvider::_participants{};
std::uint64_t FE1VacancyOccupancyProvider::_clockWorldLoadIdentity = 0;
double FE1VacancyOccupancyProvider::_lastGameplaySeconds = 0.0;
bool FE1VacancyOccupancyProvider::_hasLastGameplaySeconds = false;
bool FE1VacancyOccupancyProvider::_clockInvalid = false;
bool FE1VacancyOccupancyProvider::_hasParticipantBaseline = false;
bool FE1VacancyOccupancyProvider::_rosterTransitionPending = false;

/** Registers bounded clock sampling and the loader's authoritative player transition callbacks. */
bool FE1VacancyOccupancyProvider::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
        || self->hooks->Engine->IsGameThread == nullptr || self->hooks->Players == nullptr
        || self->hooks->Players->RegisterOnPlayerJoined == nullptr
        || self->hooks->Players->UnregisterOnPlayerJoined == nullptr
        || self->hooks->Players->RegisterOnPlayerLeft == nullptr
        || self->hooks->Players->UnregisterOnPlayerLeft == nullptr)
    {
        return false;
    }

    _self = self;
    _readyWorld = nullptr;
    _readyWorldLoadIdentity = 0;
    _participants.clear();
    _clockWorldLoadIdentity = 0;
    _lastGameplaySeconds = 0.0;
    _hasLastGameplaySeconds = false;
    _clockInvalid = false;
    _hasParticipantBaseline = false;
    _rosterTransitionPending = false;
    if (!PlayerRestorationService::Initialize(self))
    {
        _self = nullptr;
        LOG_ERROR("Replay: authoritative occupancy initialization rejected because native player restoration readiness is unavailable");
        return false;
    }
    self->hooks->Players->RegisterOnPlayerJoined(HandlePlayerJoined);
    self->hooks->Players->RegisterOnPlayerLeft(HandlePlayerLeft);
    LOG_INFO("Replay: authoritative occupancy sampling enabled for standalone, listen host, and dedicated server worlds");
    return true;
}

/** Unregisters lifecycle callbacks and clears borrowed world and participant evidence. */
void FE1VacancyOccupancyProvider::Shutdown()
{
    PlayerRecoveryService::Shutdown();
    PlayerRestorationService::Shutdown();
    if (_self != nullptr && _self->hooks != nullptr && _self->hooks->Players != nullptr)
    {
        _self->hooks->Players->UnregisterOnPlayerJoined(HandlePlayerJoined);
        _self->hooks->Players->UnregisterOnPlayerLeft(HandlePlayerLeft);
    }

    _self = nullptr;
    _readyWorld = nullptr;
    _readyWorldLoadIdentity = 0;
    _participants.clear();
    _clockWorldLoadIdentity = 0;
    _lastGameplaySeconds = 0.0;
    _hasLastGameplaySeconds = false;
    _clockInvalid = false;
    _hasParticipantBaseline = false;
    _rosterTransitionPending = false;
}

/** Associates readiness with the current facility load after native experience completion. */
void FE1VacancyOccupancyProvider::NotifyExperienceReady(SDK::UWorld* world)
{
    if (_self == nullptr || world == nullptr
        || GameplayAuthorityService::ReadMode(world) == GameplayAuthorityMode::Unknown)
    {
        return;
    }

    FacilityRuntimeState& state = FE1Facility::RuntimeState();
    if (state.VacancyWorld != world || state.WorldLoadIdentity == 0)
    {
        return;
    }

    _readyWorld = world;
    _readyWorldLoadIdentity = state.WorldLoadIdentity;
    _participants.clear();
    _hasParticipantBaseline = false;
    _rosterTransitionPending = true;
}

/** Invalidates one observation after ModLoader reports PostLogin or Logout. */
void FE1VacancyOccupancyProvider::NotifyRosterTransition()
{
    _rosterTransitionPending = true;
}

/** Retires recovery identities at the same native world-end boundary as facility state. */
void FE1VacancyOccupancyProvider::NotifyWorldEnding(SDK::UWorld* world)
{
    PlayerRecoveryService::OnWorldEnding(world);
    PlayerRestorationService::OnWorldEnding(world);
}

/** Marks PostLogin as unresolved until the next complete controller/PlayerState snapshot. */
void FE1VacancyOccupancyProvider::HandlePlayerJoined(void* playerController)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::PlayerJoined);
    FacilityRuntimeState& state = FE1Facility::RuntimeState();
    SDK::UWorld* world = FacilityInspection::CurrentWorld(_self);
    PlayerRestorationService::OnPlayerJoined(playerController, world);
    PlayerRecoveryService::OnPlayerJoined(playerController, world, state.WorldLoadIdentity);
    NotifyRosterTransition();
}

/** Marks Logout as unresolved before ModLoader forwards the native teardown call. */
void FE1VacancyOccupancyProvider::HandlePlayerLeft(void* exitingController)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::PlayerLeft);
    PlayerRestorationService::OnPlayerLeft(exitingController);
    PlayerRecoveryService::OnPlayerLeft(exitingController);
    NotifyRosterTransition();
}

/** Validates one native clock sample and resets its baseline at a new world load. */
bool FE1VacancyOccupancyProvider::ObserveGameplayClock(FacilityRuntimeState& state,
    SDK::UWorld* world, double* gameplaySeconds)
{
    if (gameplaySeconds == nullptr)
    {
        return false;
    }

    if (_clockWorldLoadIdentity != state.WorldLoadIdentity)
    {
        _clockWorldLoadIdentity = state.WorldLoadIdentity;
        _hasLastGameplaySeconds = false;
        _clockInvalid = false;
    }

    *gameplaySeconds = NativeApi::Functions().GetGameplayTimeSeconds(world);
    const bool finite = std::isfinite(*gameplaySeconds);
    if (!finite || (_hasLastGameplaySeconds && *gameplaySeconds < _lastGameplaySeconds))
    {
        if (!_clockInvalid)
        {
            FacilityVacancyLifecycle::InvalidateClock(state);
        }
        _clockInvalid = true;
        _hasLastGameplaySeconds = finite;
        _lastGameplaySeconds = finite ? *gameplaySeconds : 0.0;
        return false;
    }

    _lastGameplaySeconds = *gameplaySeconds;
    _hasLastGameplaySeconds = true;
    _clockInvalid = false;
    return true;
}

/** Compares participant and pawn identities while keeping those details out of lifecycle state. */
bool FE1VacancyOccupancyProvider::SameParticipants(const AggregateOccupancySnapshot& snapshot)
{
    if (!_hasParticipantBaseline || snapshot.Participants.size() != _participants.size())
    {
        return false;
    }

    for (std::size_t index = 0; index < _participants.size(); ++index)
    {
        if (_participants[index].ControllerIdentity != snapshot.Participants[index].ParticipantIdentity
            || _participants[index].PawnIdentity != snapshot.Participants[index].PawnIdentity)
        {
            return false;
        }
    }

    return true;
}

/** Replaces the provider baseline only with a complete current roster snapshot. */
bool FE1VacancyOccupancyProvider::ObserveParticipantIdentities(
    const AggregateOccupancySnapshot& snapshot)
{
    if (!snapshot.RosterComplete)
    {
        return false;
    }

    const bool changed = _hasParticipantBaseline && !SameParticipants(snapshot);
    _participants.clear();
    _participants.reserve(snapshot.Participants.size());
    for (const ParticipantOccupancy& participant : snapshot.Participants)
    {
        ParticipantIdentity participantIdentity{};
        participantIdentity.ControllerIdentity = participant.ParticipantIdentity;
        participantIdentity.PawnIdentity = participant.PawnIdentity;
        _participants.push_back(participantIdentity);
    }

    _hasParticipantBaseline = true;
    return changed;
}

/** Publishes a complete aggregate occupancy sample to the facility-neutral lifecycle. */
void FE1VacancyOccupancyProvider::PublishSnapshot(FacilityRuntimeState& state,
    SDK::UWorld* world, const AggregateOccupancySnapshot& snapshot, double gameplaySeconds)
{
    AggregateOccupancyEvidence evidence{};
    evidence.WorldLoadIdentity = state.WorldLoadIdentity;
    evidence.RosterComplete = snapshot.RosterComplete;
    evidence.Classification = snapshot.Classification;
    FacilityVacancyLifecycle::ObserveAggregateOccupancy(state, world, evidence, gameplaySeconds);
}

/** Samples aggregate occupancy and wakes a deferred save when Outside becomes authoritative. */
void FE1VacancyOccupancyProvider::ObserveTick(SDK::UWorld* world)
{
    if (world == nullptr || _self == nullptr)
    {
        return;
    }

    FacilityRuntimeState& state = FE1Facility::RuntimeState();
    if (state.VacancyWorld != world || state.WorldLoadIdentity == 0
        || _readyWorld != world || _readyWorldLoadIdentity != state.WorldLoadIdentity)
    {
        return;
    }

    const AggregateOccupancySnapshot snapshot = FacilityOccupancy::ReadAggregate(
        world, FE1Facility::Definition());
    const bool participantChanged = ObserveParticipantIdentities(snapshot);
    const bool lifecycleTransition = _rosterTransitionPending;
    _rosterTransitionPending = false;
    if (participantChanged || lifecycleTransition)
    {
        FacilityVacancyLifecycle::InvalidateOccupancy(state);
        return;
    }

    if (PlayerRecoveryService::Observe(world, state.WorldLoadIdentity, snapshot,
        FE1Facility::Definition().PlayerRecoveries))
    {
        FacilityVacancyLifecycle::InvalidateOccupancy(state);
        return;
    }

    if (!snapshot.RosterComplete || snapshot.Classification == OccupancyResult::Unknown)
    {
        PublishSnapshot(state, world, snapshot, 0.0);
        return;
    }

    const bool occupancyWasOutside = state.VacancyOccupancyKnown && !state.VacancyOccupied;
    const bool occupancyIsOutside = snapshot.Classification == OccupancyResult::Outside;
    if (!occupancyWasOutside && occupancyIsOutside && state.SaveLoadRearmPending
        && state.SaveLoadAdmissionDeferred)
    {
        LOG_INFO("Replay: deferred completed save admission resumed after aggregate occupancy became Outside");
        FE1Progression::StartPendingSaveLoadRearm();
    }

    double gameplaySeconds = 0.0;
    if (!ObserveGameplayClock(state, world, &gameplaySeconds))
    {
        FacilityVacancyLifecycle::InvalidateOccupancy(state);
        return;
    }

    PublishSnapshot(state, world, snapshot, gameplaySeconds);
}
}
