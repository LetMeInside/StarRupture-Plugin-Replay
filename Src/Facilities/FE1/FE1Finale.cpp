/** Restores the authored FE1 station, timelines and completion provenance. */
#include "FE1Finale.h"
#include "FE1Facility.h"
#include "FE1Progression.h"
#include "Facilities/FacilityDefinition.h"
#include "Native/NativeApi.h"
#include "Services/Presentation/CompletionPresentation.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/Facility/FacilityOccupancy.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include "Services/Regeneration/SpawnerRegeneration.h"
#include "Services/Regeneration/TimelineOperations.h"
#include "plugin_helpers.h"

#include <algorithm>
#include <cstring>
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
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#include "LevelSequence_classes.hpp"
#include "MassEntity_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
/** Receives a prepared actor request after the native engine tick returns. */
void FE1Finale::RunPendingFinaleActorInitialization(void* context)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    SDK::ULevel* level = static_cast<SDK::ULevel*>(context);
    SDK::UWorld* world = facilityState.FinaleReplayWorld;
    facilityState.FinaleActorEvaluationQueued = false;
    if (!facilityState.FinaleReplayPrepared || world == nullptr || level == nullptr
        || level != facilityState.FinaleReplayLevel || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || FacilityLifecycle::RuntimeSelf() == nullptr || FacilityLifecycle::RuntimeSelf()->hooks == nullptr
        || FacilityLifecycle::RuntimeSelf()->hooks->Engine == nullptr || FacilityLifecycle::RuntimeSelf()->hooks->Engine->IsGameThread == nullptr
        || !FacilityLifecycle::RuntimeSelf()->hooks->Engine->IsGameThread())
    {
        LOG_WARN("Replay: finale resident rearm deferred; prepared world or post-tick thread changed");
        return;
    }

    if (!Replay::FacilityInspection::IsLevelResidentInWorld(world, level))
    {
        facilityState.FinaleReplayLevel = nullptr;
        facilityState.FinaleActorBeginPlayMask = 0;
        LOG_INFO("Replay: finale resident rearm deferred; callback-supplied cell level streamed out before post-tick continuation");
        return;
    }

    ApplyPreparedFinaleToResidentActors(world, level);
#else
    (void)context;
#endif
}

/** Prepares only the existing station record after the full unloaded-case gate passes. */
bool FE1Finale::PrepareFinaleReplayForWorld(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    facilityState.FinaleReplayAttempted = true;
    facilityState.FinaleReplayWorld = world;
    facilityState.FinaleReplayLevel = nullptr;
    facilityState.FinaleActorBeginPlayMask = 0;
    if (world == nullptr || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf()))
    {
        LOG_WARN("Replay: finale reset denied; authoritative world is unavailable");
        return false;
    }

    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    int32_t radiation = -1;
    if (!InspectFinaleReplayOwnerState(world, &record, &radiation))
    {
        LOG_WARN("Replay: finale reset denied; standalone authority, Active completion, outside player, or completed station record is unverified");
        return false;
    }

    std::size_t residentActors = 0;
    if (!InspectFinaleCellResidency(world, &residentActors) || residentActors != 0)
    {
        LOG_WARN("Replay: finale reset denied; authored station, child, or finale spawner actors are resident or their levels are unreadable count=%llu",
            static_cast<unsigned long long>(residentActors));
        return false;
    }

    if (!ConfirmNoFinaleSpawnerWork(world))
    {
        LOG_WARN("Replay: finale reset denied; native timeline-owned spawner state is not clean");
        return false;
    }

    return ApplyFinaleReplayPreparation(world, record, radiation);
#else
    (void)world;
    return false;
#endif
}

/** Holds station interaction closed until its resident timeline set is ready. */
bool FE1Finale::ApplyFinaleReplayPreparation(SDK::UWorld* world,
    SDK::FMegamachineTimelineDeviceSaveData* record, int32_t radiation)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (world == nullptr || record == nullptr || radiation < 0)
    {
        return false;
    }

    record->State = SDK::ECrMegamachineDeviceState::Running;
    record->CurrentTime = 0.0f;
    facilityState.FinaleRadiationBefore = radiation;
    facilityState.FinaleReplayPrepared = true;
    facilityState.FinaleChildTimelineMask = 0;
    LOG_INFO("Replay: finale save-load preparation passed; station record held Running at time 0 while the original restore path settles, global Active=yes radiation=%d; awaiting natural station and three child BeginPlay callbacks",
        radiation);
    if (!VerifyPreparedFinaleState(world, radiation, false))
    {
        facilityState.FinaleReplayPrepared = false;
        LOG_WARN("Replay: finale reset denied after preparation; authoritative state verification failed");
        return false;
    }

    return true;
#else
    (void)world;
    (void)record;
    (void)radiation;
    return false;
#endif
}

/** Validates the known completed station record and untouched global progression. */
bool FE1Finale::InspectFinaleReplayOwnerState(SDK::UWorld* world,
    SDK::FMegamachineTimelineDeviceSaveData** record, int32_t* radiation)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || record == nullptr || radiation == nullptr)
    {
        return false;
    }

    auto* gameState = static_cast<SDK::ACrGameStateBase*>(world->GameState);
    bool globalActive = false;
    const bool recordKnown = FE1Progression::ReadStationRecord(gameState, record);
    const bool completionKnown = FE1Progression::IsForgottenEngineActive(gameState, &globalActive);
    const auto occupancy = Replay::FacilityOccupancy::ReadLocalPlayer(world, Replay::FE1Facility::Definition());
    *radiation = gameState != nullptr && gameState->MapMenuDataReplicationHelper != nullptr
        ? gameState->MapMenuDataReplicationHelper->CurrentRadiationLevelReplicated : -1;
    const bool eligible = world->NetDriver == nullptr && gameState != nullptr
        && gameState->Role == SDK::ENetRole::ROLE_Authority && completionKnown && globalActive
        && occupancy == Replay::OccupancyResult::Outside && recordKnown && *record != nullptr
        && (*record)->bWasActivated
        && (*record)->State == SDK::ECrMegamachineDeviceState::ReadyToStart
        && (*record)->CurrentTime > 0.0f && *radiation >= 0;
    if (!eligible)
    {
        const char* occupancyName = occupancy == Replay::OccupancyResult::Outside ? "outside"
            : occupancy == Replay::OccupancyResult::Inside ? "inside" : "unknown";
        LOG_WARN("Replay: finale owner preflight standalone=%s authority=%s Active=%s occupancy=%s station-record=%s activated=%s state=%d time=%.3f radiation=%d",
            world->NetDriver == nullptr ? "yes" : "no",
            gameState != nullptr && gameState->Role == SDK::ENetRole::ROLE_Authority ? "yes" : "no",
            completionKnown && globalActive ? "yes" : "no", occupancyName,
            recordKnown ? "present" : "missing",
            *record != nullptr && (*record)->bWasActivated ? "yes" : "no",
            *record != nullptr ? static_cast<int32_t>((*record)->State) : -1,
            *record != nullptr ? (*record)->CurrentTime : -1.0f, *radiation);
    }

    return eligible;
#else
    (void)world;
    (void)record;
    (void)radiation;
    return false;
#endif
}

/** Requires the verified finale GUIDs to have no saved finish, live entity, or request. */
bool FE1Finale::ConfirmNoFinaleSpawnerWork(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || Replay::NativeApi::Functions().GetMassEnemySpawnSubsystem == nullptr)
    {
        LOG_WARN("Replay: finale native preflight unavailable; authoritative spawn subsystem binding or world is missing");
        return false;
    }

    std::vector<std::array<std::uint32_t, 4>> finaleGuids(
        Replay::FE1Facility::Definition().FinaleSpawnerGuids.begin(), Replay::FE1Facility::Definition().FinaleSpawnerGuids.end());
    SDK::UMassEnemySpawnSubsystem* spawnSubsystem = Replay::NativeApi::Functions().GetMassEnemySpawnSubsystem(world);
    void* finishedGuids = nullptr;
    if (spawnSubsystem == nullptr || !FE1Progression::OrdinarySpawnerOperations().ReadFinishedSpawnerGuids(spawnSubsystem, &finishedGuids))
    {
        LOG_WARN("Replay: finale native preflight unavailable; live finished-spawner set could not be read");
        return false;
    }

    const std::size_t finishedMatches = FE1Progression::OrdinarySpawnerOperations().CountGuidSnapshot(finishedGuids, finaleGuids);
    std::size_t validEntities = 0;
    std::size_t invalidHandles = 0;
    if (!FE1Progression::OrdinarySpawnerOperations().InspectRegisteredSpawnerEntities(world, finaleGuids, &validEntities, &invalidHandles))
    {
        LOG_WARN("Replay: finale native preflight unavailable; handler map or Mass entity manager could not be inspected");
        return false;
    }

    std::size_t pendingRequests = 0;
    if (!FE1Progression::OrdinarySpawnerOperations().InspectPendingSpawnRequests(world, finaleGuids, &pendingRequests))
    {
        LOG_WARN("Replay: finale native preflight unavailable; pending spawn request collection could not be inspected");
        return false;
    }

    LOG_INFO("Replay: timeline-owned finale admission GUIDs=%llu finished=%llu Mass-registrations-valid/invalid=%llu/%llu pending-requests=%llu",
        static_cast<unsigned long long>(finaleGuids.size()),
        static_cast<unsigned long long>(finishedMatches),
        static_cast<unsigned long long>(validEntities),
        static_cast<unsigned long long>(invalidHandles),
        static_cast<unsigned long long>(pendingRequests));
    return finishedMatches == 0 && validEntities == 0 && invalidHandles == 0
        && pendingRequests == 0;
#else
    (void)world;
    return false;
#endif
}

/** Counts resident finale actors from the direct, SDK-validated ULevel::Actors array. */
bool FE1Finale::InspectFinaleCellResidency(SDK::UWorld* world,
    std::size_t* residentFinaleActors)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || residentFinaleActors == nullptr)
    {
        return false;
    }

    *residentFinaleActors = 0;
    for (SDK::ULevel* level : world->Levels)
    {
        std::string packageName;
        if (!Replay::FacilityInspection::GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        if (!Replay::FE1Facility::Definition().IsFinaleCell(packageName.c_str()))
        {
            continue;
        }

        if (!CountResidentFinaleActors(&level->Actors, residentFinaleActors))
        {
            return false;
        }
    }

    return true;
#else
    (void)world;
    (void)residentFinaleActors;
    return false;
#endif
}

/** Counts only the exact station, three child sequences, and 42 finale spawner GUIDs. */
bool FE1Finale::CountResidentFinaleActors(const UC::TArray<SDK::AActor*>* actors,
    std::size_t* residentFinaleActors)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actors == nullptr || residentFinaleActors == nullptr)
    {
        return false;
    }

    for (int32_t index = 0; index < actors->Num(); ++index)
    {
        SDK::AActor* actor = actors->operator[](index);
        if (actor == nullptr || actor->Class == nullptr)
        {
            continue;
        }

        const std::string className = actor->Class->GetName();
        if (className == "BP_EngineControlStation_Sequencer_C")
        {
            ++*residentFinaleActors;
        }
        else if (GetFinaleChildTimelineIndex(actor) >= 0)
        {
            ++*residentFinaleActors;
        }
        else if (Replay::FacilityInspection::IsActorClass(actor, "CrAISpawner"))
        {
            SDK::FGuid guid{};
            if (!Replay::FacilityInspection::ReadSpawnerGuid(static_cast<SDK::ACrAISpawner*>(actor), &guid))
            {
                return false;
            }

            if (IsFinaleSpawnerGuid(guid))
            {
                ++*residentFinaleActors;
            }
        }
    }

    return true;
#else
    (void)actors;
    (void)residentFinaleActors;
    return false;
#endif
}

/** Compares a native GUID to the verified finale-only admission manifest. */
bool FE1Finale::IsFinaleSpawnerGuid(const SDK::FGuid& spawnerGuid)
{
#ifdef MODLOADER_CLIENT_BUILD
    const std::array<std::uint32_t, 4> words{
        static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
        static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
    const auto& finaleGuids = Replay::FE1Facility::Definition().FinaleSpawnerGuids;
    return std::find(finaleGuids.begin(), finaleGuids.end(), words) != finaleGuids.end();
#else
    (void)spawnerGuid;
    return false;
#endif
}

/** Collects one exact station and one placed child actor for each authored wave. */
bool FE1Finale::CollectResidentFinaleActors(SDK::UWorld* world,
    SDK::ULevel* level,
    SDK::ACrMegamachineMainEngine** station,
    std::array<SDK::ACrTimelineEvent*, 3>* childTimelines)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || level == nullptr || station == nullptr || childTimelines == nullptr)
    {
        return false;
    }

    *station = nullptr;
    childTimelines->fill(nullptr);
    if (!Replay::FacilityInspection::IsLevelResidentInWorld(world, level))
    {
        return false;
    }

    std::string packageName;
    if (!Replay::FacilityInspection::GetLevelCellPackageName(level, &packageName)
        || packageName != "3805HNIVPJ4QZD0DISUJO4TOI"
        || !InspectOneFinaleCellLevel(level, station, childTimelines))
    {
        return false;
    }

    if (*station == nullptr
        || std::find(childTimelines->begin(), childTimelines->end(), nullptr) != childTimelines->end())
    {
        LOG_INFO("Replay: finale resident set incomplete; station=%s waves=%s%s%s",
            *station != nullptr ? "present" : "missing",
            (*childTimelines)[0] != nullptr ? "1" : "-",
            (*childTimelines)[1] != nullptr ? "2" : "-",
            (*childTimelines)[2] != nullptr ? "3" : "-");
        return false;
    }

    return true;
#else
    (void)world;
    (void)level;
    (void)station;
    (void)childTimelines;
    return false;
#endif
}

/** Reads the direct SDK actor array from the supplied, already-resident finale level. */
bool FE1Finale::InspectOneFinaleCellLevel(SDK::ULevel* level,
    SDK::ACrMegamachineMainEngine** station,
    std::array<SDK::ACrTimelineEvent*, 3>* childTimelines)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (level == nullptr)
    {
        return false;
    }

    return CollectOneFinaleCellActors(&level->Actors, station, childTimelines);
#else
    (void)level;
    (void)station;
    (void)childTimelines;
    return false;
#endif
}

/** Adds exact resident station and child actors while rejecting duplicates. */
bool FE1Finale::CollectOneFinaleCellActors(const UC::TArray<SDK::AActor*>* actors,
    SDK::ACrMegamachineMainEngine** station,
    std::array<SDK::ACrTimelineEvent*, 3>* childTimelines)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actors == nullptr || station == nullptr || childTimelines == nullptr)
    {
        return false;
    }

    for (int32_t index = 0; index < actors->Num(); ++index)
    {
        SDK::AActor* actor = actors->operator[](index);
        if (!CollectFinaleActor(actor, station, childTimelines))
        {
            return false;
        }
    }

    return true;
#else
    (void)actors;
    (void)station;
    (void)childTimelines;
    return false;
#endif
}

/** Adds one station or wave actor after checking its exact authored identity. */
bool FE1Finale::CollectFinaleActor(SDK::AActor* actor,
    SDK::ACrMegamachineMainEngine** station,
    std::array<SDK::ACrTimelineEvent*, 3>* childTimelines)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actor == nullptr || actor->Class == nullptr || station == nullptr
        || childTimelines == nullptr)
    {
        return true;
    }

    const std::string className = actor->Class->GetName();
    if (className == "BP_EngineControlStation_Sequencer_C")
    {
        if (*station != nullptr || !IsExactFinaleStation(actor))
        {
            LOG_WARN("Replay: finale resident scan found a duplicate station or station GUID mismatch");
            return false;
        }

        *station = static_cast<SDK::ACrMegamachineMainEngine*>(actor);
        return true;
    }

    const int32_t childIndex = GetFinaleChildTimelineIndex(actor);
    if (childIndex < 0)
    {
        return true;
    }

    if ((*childTimelines)[childIndex] != nullptr)
    {
        LOG_WARN("Replay: finale resident scan found duplicate authored child timeline index=%d", childIndex + 1);
        return false;
    }

    (*childTimelines)[childIndex] = static_cast<SDK::ACrTimelineEvent*>(actor);
    return true;
#else
    (void)actor;
    (void)station;
    (void)childTimelines;
    return false;
#endif
}

/** Resolves the exact placed wave index from its existing sequence actor relationship. */
int32_t FE1Finale::GetFinaleChildTimelineIndex(const SDK::AActor* actor)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actor == nullptr || actor->Class == nullptr)
    {
        return -1;
    }

    const std::string className = actor->Class->GetName();
    if (className.find("BP_MainEngine_Event_WavE_") != 0)
    {
        return -1;
    }

    const auto* sequenceActor = static_cast<const SDK::ALevelSequenceActor*>(actor);
    if (sequenceActor->LevelSequenceAsset == nullptr)
    {
        return -1;
    }

    const std::string assetName = sequenceActor->LevelSequenceAsset->GetName();
    if (assetName == "LS_FE_MainEngineActivation_Wave_1")
    {
        return 0;
    }

    if (assetName == "LS_FE_MainEngineActivation_Wave_2")
    {
        return 1;
    }

    if (assetName == "LS_FE_MainEngineActivation_Wave_3")
    {
        return 2;
    }

    return -1;
#else
    (void)actor;
    return -1;
#endif
}

/** Verifies that a supplied station is the known authored instance, not a class peer. */
bool FE1Finale::IsExactFinaleStation(const SDK::AActor* actor)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actor == nullptr || actor->Class == nullptr
        || actor->Class->GetName() != "BP_EngineControlStation_Sequencer_C")
    {
        return false;
    }

    const auto* station = static_cast<const SDK::ACrMegamachineMainEngine*>(actor);
    return static_cast<std::uint32_t>(station->Guid.A) == 0xF1406BABu
        && static_cast<std::uint32_t>(station->Guid.B) == 0x4354DEA6u
        && static_cast<std::uint32_t>(station->Guid.C) == 0x91B4FA9Fu
        && static_cast<std::uint32_t>(station->Guid.D) == 0xE5D0CD88u;
#else
    (void)actor;
    return false;
#endif
}

/** Validates the complete resident actor set before rewinding any sequence. */
bool FE1Finale::ValidateResidentFinaleActors(
    SDK::ACrMegamachineMainEngine* station,
    const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (station == nullptr || !IsExactFinaleStation(station))
    {
        LOG_WARN("Replay: finale resident preflight denied; exact placed station identity is unavailable");
        return false;
    }

    if (!station->bWasActivated || station->ItemNeededToUnlock.Get() == nullptr
        || station->State != SDK::ECrMegamachineDeviceState::Running || station->bIsLoading
        || station->CurrentState != SDK::ECrTimelineState::Stopped
        || station->RegisteredSpawners.Num() != 0 || station->ActiveSpawners.Num() != 0)
    {
        LOG_WARN("Replay: finale station preflight activated=%s prerequisite=%s native-state=%d loading=%s timeline-state=%d registered/active=%d/%d",
            station->bWasActivated ? "yes" : "no",
            station->ItemNeededToUnlock.Get() != nullptr ? "present" : "missing",
            static_cast<int32_t>(station->State), station->bIsLoading ? "yes" : "no",
            static_cast<int32_t>(station->CurrentState), station->RegisteredSpawners.Num(),
            station->ActiveSpawners.Num());
        return false;
    }

    for (std::size_t index = 0; index < childTimelines.size(); ++index)
    {
        SDK::ACrTimelineEvent* timeline = childTimelines[index];
        if (timeline != nullptr && timeline->CurrentState == SDK::ECrTimelineState::Stopped
            && timeline->RegisteredSpawners.Num() == 0 && timeline->ActiveSpawners.Num() == 0)
        {
            continue;
        }

        LOG_WARN("Replay: finale child preflight index=%llu timeline-state=%d registered/active=%d/%d",
            static_cast<unsigned long long>(index + 1),
            timeline != nullptr ? static_cast<int32_t>(timeline->CurrentState) : -1,
            timeline != nullptr ? timeline->RegisteredSpawners.Num() : -1,
            timeline != nullptr ? timeline->ActiveSpawners.Num() : -1);
        return false;
    }

    return true;
#else
    (void)station;
    (void)childTimelines;
    return false;
#endif
}

/** Resets each original wave timeline and records one successful initialization per wave. */
bool FE1Finale::RearmResidentFinaleChildren(
    const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    for (std::size_t index = 0; index < childTimelines.size(); ++index)
    {
        const std::uint8_t childBit = static_cast<std::uint8_t>(1u << index);
        if ((facilityState.FinaleChildTimelineMask & childBit) != 0)
        {
            continue;
        }

        if (!TimelineOperations::ResetStoppedTimeline(childTimelines[index]))
        {
            LOG_WARN("Replay: finale reset denied; authored child timeline failed its Stopped/zero-playhead validation");
            return false;
        }

        facilityState.FinaleChildTimelineMask = static_cast<std::uint8_t>(facilityState.FinaleChildTimelineMask | childBit);
        LOG_INFO("Replay: original finale child timeline %llu reset and checkpointed at zero through native timeline operations",
            static_cast<unsigned long long>(index + 1));
    }

    return facilityState.FinaleChildTimelineMask == 0x07;
#else
    (void)childTimelines;
    return false;
#endif
}

/** Applies the prepared rearm once the exact station and all three waves are resident. */
bool FE1Finale::ApplyPreparedFinaleToResidentActors(SDK::UWorld* world,
    SDK::ULevel* level)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    SDK::ACrMegamachineMainEngine* station = nullptr;
    std::array<SDK::ACrTimelineEvent*, 3> children{};
    if (!CollectResidentFinaleActors(world, level, &station, &children))
    {
        LOG_INFO("Replay: finale resident initialization waiting for the exact station and all three original wave actors");
        return false;
    }

    if (!VerifyPreparedFinaleState(world, facilityState.FinaleRadiationBefore, false))
    {
        LOG_WARN("Replay: finale resident rearm denied; prepared station record or global progression changed before actor initialization");
        facilityState.FinaleReplayPrepared = false;
        return false;
    }

    if (!ValidateResidentFinaleActors(station, children))
    {
        LOG_WARN("Replay: finale resident rearm denied; station prerequisite, loading, timeline state, or owned spawner arrays are inconsistent");
        facilityState.FinaleReplayPrepared = false;
        return false;
    }

    if (!RearmResidentFinaleChildren(children))
    {
        return false;
    }

    if (!RearmResidentFinaleStation(world, station))
    {
        facilityState.FinaleReplayPrepared = false;
        return false;
    }

    facilityState.FinaleReplayPrepared = false;
    facilityState.FinaleReplayLevel = nullptr;
    CompletionPresentation::ArmReplayCompletion(FE1Facility::Definition(), world);
    LOG_INFO("Replay: local Control Station core requirement restored and original finale timelines reset; ready for native core acceptance before ACTIVATE");
    return true;
#else
    (void)world;
    (void)level;
    return false;
#endif
}

/** Rewinds the parent and restores the local station's authored core requirement. */
bool FE1Finale::RearmResidentFinaleStation(SDK::UWorld* world,
    SDK::ACrMegamachineMainEngine* station)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (world == nullptr || station == nullptr || facilityState.FinaleChildTimelineMask != 0x07
        || !TimelineOperations::ResetStoppedTimeline(station) || !SetFinaleStationMissingParts(station))
    {
        return false;
    }

    station->SaveMachineState();
    if (!VerifyPreparedFinaleState(world, facilityState.FinaleRadiationBefore, true))
    {
        LOG_WARN("Replay: finale reset denied after resident rearm; station record or global progression verification failed");
        return false;
    }

    return true;
#else
    (void)world;
    (void)station;
    return false;
#endif
}

/** Calls the exact placed Blueprint setter through its supplied class metadata. */
bool FE1Finale::SetFinaleStationMissingParts(
    SDK::ACrMegamachineMainEngine* station)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (station == nullptr || !IsExactFinaleStation(station) || station->Class == nullptr)
    {
        return false;
    }

    SDK::UFunction* stateSetter = station->Class->GetFunction(
        "BP_EngineControlStation_Sequencer_C", "SetState");
    if (stateSetter == nullptr)
    {
        LOG_WARN("Replay: finale reset denied; exact station Blueprint SetState function is unavailable on its class");
        return false;
    }

    std::uint64_t stateParameter = static_cast<std::uint8_t>(
        SDK::ECrMegamachineDeviceState::MissingParts);
    station->ProcessEvent(stateSetter, &stateParameter);
    station->bWasActivated = false;
    return station->State == SDK::ECrMegamachineDeviceState::MissingParts
        && !station->bWasActivated;
#else
    (void)station;
    return false;
#endif
}

/** Confirms local station phase and unchanged Active/radiation after each preparation stage. */
bool FE1Finale::VerifyPreparedFinaleState(SDK::UWorld* world,
    int32_t radiationBefore, bool localCoreRequirementRestored)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>(world->GameState);
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    bool globalActive = false;
    const bool completionKnown = FE1Progression::IsForgottenEngineActive(gameState, &globalActive);
    const bool recordKnown = FE1Progression::ReadStationRecord(gameState, &record);
    const int32_t radiationAfter = gameState != nullptr
        && gameState->MapMenuDataReplicationHelper != nullptr
        ? gameState->MapMenuDataReplicationHelper->CurrentRadiationLevelReplicated : -1;
    const SDK::ECrMegamachineDeviceState expectedState = localCoreRequirementRestored
        ? SDK::ECrMegamachineDeviceState::MissingParts
        : facilityState.FinaleChildTimelineMask == 0x07
            ? SDK::ECrMegamachineDeviceState::ReadyToStart
            : SDK::ECrMegamachineDeviceState::Running;
    const bool stationActivationValid = record != nullptr
        && record->bWasActivated != localCoreRequirementRestored;
    const bool stationRecordValid = recordKnown && record != nullptr && stationActivationValid
        && record->State == expectedState && record->CurrentTime == 0.0f;
    LOG_INFO("Replay: finale state verification station=%s local-core-required=%s record-state=%d time=%.3f FE-active=%s radiation-before/after=%d/%d",
        stationRecordValid ? "valid" : "invalid",
        localCoreRequirementRestored ? "yes" : "no",
        record != nullptr ? static_cast<int32_t>(record->State) : -1,
        record != nullptr ? record->CurrentTime : -1.0f,
        completionKnown && globalActive ? "Active" : "changed/unknown",
        radiationBefore, radiationAfter);
    return completionKnown && globalActive && stationRecordValid
        && radiationBefore >= 0 && radiationAfter == radiationBefore;
#else
    (void)world;
    (void)radiationBefore;
    (void)localCoreRequirementRestored;
    return false;
#endif
}

/** Queues one post-tick scan after all four original finale actors begin play. */
void FE1Finale::ObserveFacilityTimelineBeginPlay(SDK::AActor* actor)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (!facilityState.FinaleReplayPrepared || facilityState.FinaleReplayWorld == nullptr || actor == nullptr
        || facilityState.FinaleActorEvaluationQueued || FacilityLifecycle::RuntimeSelf() == nullptr || FacilityLifecycle::RuntimeSelf()->hooks == nullptr
        || FacilityLifecycle::RuntimeSelf()->hooks->Engine == nullptr || FacilityLifecycle::RuntimeSelf()->hooks->Engine->PostToGameThread == nullptr)
    {
        return;
    }

    std::string packageName;
    SDK::ULevel* level = nullptr;
    if (!RecordFinaleActorBeginPlay(actor, &level, &packageName))
    {
        return;
    }

    facilityState.FinaleActorEvaluationQueued = true;
    LOG_INFO("Replay: station and all three original wave BeginPlay callbacks observed in cell=%s; queueing resident rearm",
        packageName.c_str());
    FacilityLifecycle::RuntimeSelf()->hooks->Engine->PostToGameThread(RunPendingFinaleActorInitialization,
        level);
#else
    (void)actor;
#endif
}

/** Records one exact finale callback role and its shared callback-supplied level. */
bool FE1Finale::RecordFinaleActorBeginPlay(SDK::AActor* actor,
    SDK::ULevel** levelForContinuation, std::string* packageName)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (actor == nullptr || actor->Class == nullptr || levelForContinuation == nullptr
        || packageName == nullptr)
    {
        return false;
    }

    const std::uint8_t actorBit = BeginPlayActorBit(actor);
    if (actorBit == 0)
    {
        return false;
    }

    SDK::UWorld* world = facilityState.FinaleReplayWorld;
    SDK::ULevel* level = actor->GetLevel();
    if (level == nullptr || level->OwningWorld != world
        || !Replay::FacilityInspection::GetLevelCellPackageName(level, packageName)
        || *packageName != "3805HNIVPJ4QZD0DISUJO4TOI")
    {
        LOG_WARN("Replay: finale BeginPlay actor denied; its direct level relationship is not the expected original generated cell");
        facilityState.FinaleReplayPrepared = false;
        return false;
    }

    if (facilityState.FinaleReplayLevel != nullptr && facilityState.FinaleReplayLevel != level)
    {
        if (Replay::FacilityInspection::IsLevelResidentInWorld(world, facilityState.FinaleReplayLevel))
        {
            LOG_WARN("Replay: finale BeginPlay actors resolved to more than one resident level");
            facilityState.FinaleReplayPrepared = false;
            return false;
        }

        facilityState.FinaleActorBeginPlayMask = 0;
    }

    facilityState.FinaleReplayLevel = level;
    facilityState.FinaleActorBeginPlayMask = static_cast<std::uint8_t>(facilityState.FinaleActorBeginPlayMask | actorBit);
    *levelForContinuation = level;
    return facilityState.FinaleActorBeginPlayMask == 0x0F;
#else
    (void)actor;
    (void)levelForContinuation;
    (void)packageName;
    return false;
#endif
}

#ifdef MODLOADER_CLIENT_BUILD
std::uint8_t FE1Finale::BeginPlayActorBit(const SDK::AActor* actor)
{
    if (actor->Class->GetName() == "BP_EngineControlStation_Sequencer_C")
    {
        return 0x01;
    }

    const int32_t childIndex = GetFinaleChildTimelineIndex(actor);
    return childIndex >= 0 ? static_cast<std::uint8_t>(1u << (childIndex + 1)) : 0;
}
#endif
}
