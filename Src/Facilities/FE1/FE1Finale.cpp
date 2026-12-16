/** Implements FE1 finale Mass admission, native identity checks, and regeneration notification. */
#include "FE1Finale.h"
#include "FE1DeviceTargets.h"
#include "FE1Facility.h"
#include "FE1FinaleSpawnerCatalog.h"
#include "FE1Progression.h"
#include "Facilities/FacilityDefinition.h"
#include "Native/NativeApi.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include "Services/GameplayAuthorityService.h"
#include "Services/Presentation/CompletionPresentationNetwork.h"
#include "Services/Regeneration/SpawnerRegeneration.h"
#include "Services/Regeneration/TimelineDeviceRegeneration.h"
#include "plugin_helpers.h"

#include <array>
#include <cstdint>
#include <vector>

#pragma push_macro("min")
#pragma push_macro("max")
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<Type*>(NativeApi::Functions().Mapped.Field.In(Object)))

namespace Replay
{
std::uint64_t FE1Finale::_notifiedWorldLoadIdentity = 0;
std::uint64_t FE1Finale::_notifiedRegenerationAttemptIdentity = 0;

/** Preflights the exact completed station and all authored finale Mass work. */
bool FE1Finale::PreflightNativeRegeneration(SDK::UWorld* world)
{
    int32_t radiation = -1;
    if (world == nullptr
        || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || !GameplayAuthorityService::AllowsGameplayMutation(world)
        || !FE1Progression::HasSharedRegenerationAdmission(world)
        || !InspectNativeRegenerationOwnerState(world, &radiation))
    {
        LOG_WARN("Replay: coordinated reset denied before native writes; FE1 finale owner preflight failed");
        return false;
    }

    const std::vector<std::array<std::uint32_t, 4>> finaleGuids(
        FE1FinaleSpawnerCatalog::GuidWords().begin(),
        FE1FinaleSpawnerCatalog::GuidWords().end());
    if (!FE1Progression::OrdinarySpawnerOperations()
        .PreflightInactiveSpawnerRetirement(world, finaleGuids))
    {
        LOG_WARN("Replay: coordinated reset denied before native writes; finale Mass retirement preflight failed");
        return false;
    }

    LOG_INFO("Replay: FE1 native regeneration preflight passed Active=yes radiation=%d finale-Mass-identities=%llu",
        radiation, static_cast<unsigned long long>(finaleGuids.size()));
    return true;
}

/** Requires native Active and helper agreement with the exact activated Running station. */
bool FE1Finale::InspectNativeRegenerationOwnerState(SDK::UWorld* world,
    int32_t* radiation)
{
    if (world == nullptr || radiation == nullptr)
    {
        return false;
    }

    auto* gameState = static_cast<SDK::ACrGameStateBase*>(
        (*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    SDK::ECrMegamachineState nativeState = SDK::ECrMegamachineState::Undefined;
    auto* mapHelper = gameState != nullptr
        ? REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState,
            SDK::ACrMapMenuDataReplicationHelper*) : nullptr;
    auto* progressionHelper = gameState != nullptr
        ? REPLAY_MAPPED_VALUE(GameStateForgottenEngineHelper, gameState,
            SDK::ACrForgottenEngineReplicationHelper*) : nullptr;
    if (!NativeApi::ReadForgottenEngineState(world, &nativeState)
        || mapHelper == nullptr || progressionHelper == nullptr
        || !FE1Progression::ReadStationRecord(gameState, &record)
        || record == nullptr)
    {
        return false;
    }

    *radiation = REPLAY_MAPPED_VALUE(RadiationLevel, mapHelper,
        decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated));
    const auto helperState = REPLAY_MAPPED_VALUE(ForgottenEngineState,
        progressionHelper,
        decltype(SDK::ACrForgottenEngineReplicationHelper::ForgottenEngineState));
    const bool active = nativeState == SDK::ECrMegamachineState::Active
        && helperState == nativeState;
    const bool exactStation = FE1Progression::IsCompletedStationRecord(world,
        *record);
    return active && exactStation && *radiation >= 0;
}

/** Retires only the authored inactive finale Mass owners and verifies pending requests. */
bool FE1Finale::RetireInactiveFinaleSpawnerWork(SDK::UWorld* world)
{
    if (world == nullptr || !GameplayAuthorityService::AllowsGameplayMutation(world))
    {
        return false;
    }

    std::vector<std::array<std::uint32_t, 4>> finaleGuids(
        FE1FinaleSpawnerCatalog::GuidWords().begin(),
        FE1FinaleSpawnerCatalog::GuidWords().end());
    auto spawners = FE1Progression::OrdinarySpawnerOperations();
    if (!spawners.RetireInactiveSpawnerBatch(world, finaleGuids))
    {
        LOG_ERROR("Replay: inactive finale Mass retirement failed; regeneration stopped");
        return false;
    }

    std::size_t pendingRequests = 0;
    if (!spawners.InspectPendingSpawnRequests(world, finaleGuids,
        &pendingRequests) || pendingRequests != 0)
    {
        LOG_ERROR("Replay: finale Mass retirement verification failed; pending requests=%llu",
            static_cast<unsigned long long>(pendingRequests));
        return false;
    }

    LOG_INFO("Replay: inactive finale Mass retirement verified identities=%llu pending-requests=0",
        static_cast<unsigned long long>(finaleGuids.size()));
    return true;
}

/** Identifies the authored station by exact generated class and persistent GUID. */
bool FE1Finale::IsExactFinaleStation(const SDK::AActor* actor)
{
    if (actor == nullptr || actor->Class == nullptr
        || actor->Class->GetName() != "BP_EngineControlStation_Sequencer_C")
    {
        return false;
    }

    const auto* station = static_cast<const SDK::ACrMegamachineMainEngine*>(actor);
    return TimelineDeviceRegeneration::MatchesGuid(station->Guid,
        FE1DeviceTargets::ControlStation);
}

/** Publishes a fully verified regeneration once for its world and attempt. */
void FE1Finale::NotifyRegenerationSucceeded(SDK::UWorld* world)
{
    auto& state = FE1Facility::RuntimeState();
    const std::uint64_t loadIdentity = state.WorldLoadIdentity;
    const std::uint64_t attemptIdentity = state.RegenerationAttemptIdentity;
    if (world == nullptr || loadIdentity == 0 || attemptIdentity == 0
        || !state.ResetBatchApplied
        || !GameplayAuthorityService::AllowsGameplayMutation(world)
        || (_notifiedWorldLoadIdentity == loadIdentity
            && _notifiedRegenerationAttemptIdentity == attemptIdentity))
    {
        return;
    }

    if (CompletionPresentationNetwork::PublishSuccessfulRegeneration(world))
    {
        _notifiedWorldLoadIdentity = loadIdentity;
        _notifiedRegenerationAttemptIdentity = attemptIdentity;
    }
}
}
