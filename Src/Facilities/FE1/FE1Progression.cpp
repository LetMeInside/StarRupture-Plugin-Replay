/** Implements the authored FE1 progression rules and the existing queued save-load dispatch. */
#include "FE1Progression.h"
#include "FE1DeviceTargets.h"
#include "FE1DoorCatalog.h"
#include "FE1Facility.h"
#include "FE1Finale.h"
#include "FE1SpawnerCatalog.h"
#include "Facilities/FacilityDefinition.h"
#include "Config/Config.h"
#include "Native/NativeApi.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/Facility/FacilityOccupancy.h"
#include "Services/Facility/FacilityResetCoordinator.h"
#include "Services/Facility/FacilityRuntimeState.h"
#include "Services/Regeneration/TimelineDeviceRegeneration.h"
#include "plugin_helpers.h"

#ifdef MODLOADER_CLIENT_BUILD
#include "FE1FoundableCatalog.h"
#include "FE1InfectionCatalog.h"
#endif

#include <algorithm>
#include <string>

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
#include "MassEntity_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
bool FE1Progression::_debugSuppressionReported = false;
std::array<FE1Progression::RedKeycardDiagnosticSnapshot, 3> FE1Progression::_lastRedKeycardDiagnostics{};

void FE1Progression::ClearKeycardDiagnostics()
{
    _lastRedKeycardDiagnostics = {};
}

/** Reports exact FE1 shortcut diagnostics after native forwarding has been decided. */
void FE1Progression::ReportKeycardValidation(SDK::ACrMegamachineDoor* door,
    bool restrictionActive, bool nativeValidationCalled, bool nativeValidationResult)
{
    const int32_t doorIndex = door == nullptr ? -1
        : GetRedKeycardShortcutIndex(door->Guid);
    if (doorIndex >= 0)
    {
        RedKeycardDiagnosticSnapshot snapshot{};
        CollectRedKeycardDiagnosticEvidence(door, restrictionActive, &snapshot);
        snapshot.nativeValidationCalled = nativeValidationCalled ? 1 : 0;
        snapshot.nativeValidationResult = nativeValidationCalled
            ? (nativeValidationResult ? 1 : 0) : -1;
        ReportRedKeycardDiagnostic(doorIndex, snapshot);
    }
}

#endif

#ifdef MODLOADER_CLIENT_BUILD
const FacilityResetPlan& FE1Progression::ResetPlan()
{
    static const FacilityResetPlan plan{
        {
            FE1SpawnerCatalog::OrdinaryNonFinaleCount,
            FE1SpawnerCatalog::ShouldResetFinishedSpawnerGuid,
            FE1Facility::Definition().IsOrdinaryCell,
            IsForgottenEngineActive
        },
        FE1DeviceTargets::BackupGenerator,
        FE1DoorCatalog::Targets,
        FE1InfectionCatalog::Placements,
        FE1InfectionCatalog::DoorProgressionVolumes,
        FE1InfectionCatalog::ResidentCells,
        FE1FoundableCatalog::Definition(),
        FE1DeviceTargets::CentralCore,
        IsCompletedSaveEligible,
        ConfirmNoResidentBackupGenerator,
        ConfirmNoResidentFE1Doors,
        "FE1",
        "backup generator",
        "generator",
        "Central Core"
    };
    return plan;
}
#endif

/** Queues one evaluation after native experience restoration on ModLoader's game thread. */
void FE1Progression::StartPendingSaveLoadRearm()
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (!facilityState.SaveLoadRearmPending || facilityState.RuntimeEvaluationQueued || FacilityLifecycle::RuntimeSelf() == nullptr
        || FacilityLifecycle::RuntimeSelf()->hooks == nullptr || FacilityLifecycle::RuntimeSelf()->hooks->Engine == nullptr
        || FacilityLifecycle::RuntimeSelf()->hooks->Engine->PostToGameThread == nullptr)
    {
        return;
    }

    facilityState.RuntimeEvaluationQueued = true;
    FacilityLifecycle::RuntimeSelf()->hooks->Engine->PostToGameThread(RunPendingSaveLoadEvaluation, nullptr);
#endif
}

/** Receives ModLoader's game-thread continuation without retaining a callback-owned world. */
void FE1Progression::RunPendingSaveLoadEvaluation(void* context)
{
    (void)context;
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    facilityState.RuntimeEvaluationQueued = false;
    if (FacilityLifecycle::RuntimeSelf() == nullptr || FacilityLifecycle::RuntimeSelf()->hooks == nullptr || FacilityLifecycle::RuntimeSelf()->hooks->Engine == nullptr
        || FacilityLifecycle::RuntimeSelf()->hooks->Engine->IsGameThread == nullptr
        || !FacilityLifecycle::RuntimeSelf()->hooks->Engine->IsGameThread())
    {
        LOG_WARN("Replay: FE reset preflight denied; game-thread continuation was not authoritative");
        return;
    }

    EvaluatePendingSaveLoad();
#endif
}

/** Consumes the matching request and invokes the reset's callback-independent entry point. */
void FE1Progression::EvaluatePendingSaveLoad()
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (!facilityState.SaveLoadRearmPending)
    {
        return;
    }

    SDK::UWorld* requestedWorld = facilityState.PendingRearmWorld;
    Replay::FacilityLifecycle::ConsumeSaveLoad(Replay::FE1Facility::RuntimeState());
    if (requestedWorld == nullptr || requestedWorld != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf()))
    {
        LOG_WARN("Replay: FE save-load admission discarded; authoritative world changed");
        return;
    }

    if (!IsCompletedSaveEligible(requestedWorld))
    {
        return;
    }

    bool cancelFinalePreparation = false;
    FacilityResetCoordinator coordinator(FacilityLifecycle::RuntimeSelf(),
        FE1Facility::Definition().ResetPlan(), facilityState);
    coordinator.ResetOrdinarySpawnerBatch(requestedWorld, cancelFinalePreparation);
    if (!cancelFinalePreparation)
    {
        FE1Finale::PrepareFinaleReplayForWorld(requestedWorld);
    }
#endif
}

/** Denies the reset if the authored generator actor is resident in either FE1 cell. */
bool FE1Progression::ConfirmNoResidentBackupGenerator(IPluginSelf* self, SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || world->Levels.Num() == 0)
    {
        return false;
    }

    for (SDK::ULevel* level : world->Levels)
    {
        if (level == nullptr || level->OwningWorld != world)
        {
            return false;
        }

        std::string packageName;
        if (!Replay::FacilityInspection::GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        if (packageName != "03JM1CC1FKTV1XF8LLAK33GZ6"
            && packageName != "AYOFNATHQWXWUMWFVMYXDQWOB")
        {
            continue;
        }

        if (!InspectBackupGeneratorCellActors(self, &level->Actors))
        {
            return false;
        }
    }

    return true;
#else
    (void)self;
    (void)world;
    return false;
#endif
}

/** Denies door mutation unless the three cells containing persistent FE1 doors are unloaded. */
bool FE1Progression::ConfirmNoResidentFE1Doors(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || world->Levels.Num() == 0)
    {
        return false;
    }

    for (SDK::ULevel* level : world->Levels)
    {
        if (level == nullptr || level->OwningWorld != world)
        {
            return false;
        }

        std::string packageName;
        if (!Replay::FacilityInspection::GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        const bool doorCell = packageName == "03JM1CC1FKTV1XF8LLAK33GZ6"
            || packageName == "AYOFNATHQWXWUMWFVMYXDQWOB"
            || packageName == "3805HNIVPJ4QZD0DISUJO4TOI";
        if (doorCell && !InspectFE1DoorCellActors(&level->Actors))
        {
            return false;
        }
    }

    return true;
#else
    (void)world;
    return false;
#endif
}

/** Searches only the supplied FE1 cell for a resident native door actor. */
bool FE1Progression::InspectFE1DoorCellActors(
    const UC::TArray<SDK::AActor*>* actors)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actors == nullptr)
    {
        return false;
    }

    for (SDK::AActor* actor : *actors)
    {
        if (actor == nullptr)
        {
            continue;
        }

        if (actor->Class == nullptr || Replay::FacilityInspection::IsActorClass(actor, "CrMegamachineDoor"))
        {
            return false;
        }
    }

    return true;
#else
    (void)actors;
    return false;
#endif
}

/** Searches one validated FE1 level's actor array for the exact generator GUID. */
bool FE1Progression::InspectBackupGeneratorCellActors(
    IPluginSelf* self, const UC::TArray<SDK::AActor*>* actors)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actors == nullptr)
    {
        return false;
    }

    for (SDK::AActor* actor : *actors)
    {
        if (actor == nullptr)
        {
            continue;
        }

        if (actor->Class == nullptr)
        {
            return false;
        }

        if (Replay::FacilityInspection::IsActorClass(actor, "CrMegamachineTimelineDevice"))
        {
            SDK::FGuid guid{};
            if (!Replay::FacilityInspection::ReadActorGuid(self, actor, "Guid", &guid)
                || Replay::TimelineDeviceRegeneration::MatchesGuid(guid, Replay::FE1DeviceTargets::BackupGenerator))
            {
                return false;
            }
        }
    }

    return true;
#else
    (void)self;
    (void)actors;
    return false;
#endif
}

/** Requires authoritative global completion, a completed station record, and an empty facility. */
bool FE1Progression::IsCompletedSaveEligible(SDK::UWorld* world)
{
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>(world->GameState);
    const SDK::ENetRole role = gameState == nullptr ? SDK::ENetRole::ROLE_None : gameState->Role;
    bool globalActive = false;
    SDK::FMegamachineTimelineDeviceSaveData* stationRecord = nullptr;
    const bool completionKnown = IsForgottenEngineActive(gameState, &globalActive);
    const bool stationRecordKnown = ReadStationRecord(gameState, &stationRecord);
    const Replay::OccupancyResult occupancy = Replay::FacilityOccupancy::ReadLocalPlayer(world, Replay::FE1Facility::Definition());
    const bool standalone = world != nullptr && world->NetDriver == nullptr;
    const bool authoritative = role == SDK::ENetRole::ROLE_Authority;
    const bool stationCompleted = stationRecordKnown && stationRecord != nullptr
        && stationRecord->bWasActivated
        && stationRecord->State == SDK::ECrMegamachineDeviceState::ReadyToStart
        && stationRecord->CurrentTime > 0.0f;
    const bool eligible = standalone && gameState != nullptr && authoritative
        && completionKnown && globalActive && occupancy == Replay::OccupancyResult::Outside
        && stationCompleted;
    if (!eligible)
    {
        const char* occupancyState = occupancy == Replay::OccupancyResult::Outside ? "outside"
            : occupancy == Replay::OccupancyResult::Inside ? "inside" : "unknown";
        const int32_t stationState = stationRecord != nullptr
            ? static_cast<int32_t>(stationRecord->State) : -1;
        const float stationTime = stationRecord != nullptr ? stationRecord->CurrentTime : -1.0f;
        LOG_WARN("Replay: FE reset admission denied; standalone=%s authority=%s completion=%s occupancy=%s station-record-known=%s activated=%s state=%d time=%.3f",
            standalone ? "yes" : "no", authoritative ? "yes" : "no",
            completionKnown && globalActive ? "Active" : "unknown-or-not-active",
            occupancyState, stationRecordKnown ? "yes" : "no",
            stationRecord != nullptr && stationRecord->bWasActivated ? "yes" : "no",
            stationState, stationTime);
    }

    return eligible;
}

/** Reads global completion from the existing GameState replication helper. */
bool FE1Progression::IsForgottenEngineActive(SDK::ACrGameStateBase* gameState,
    bool* active)
{
    if (active == nullptr || gameState == nullptr
        || gameState->ForgottenEngineReplicationHelper == nullptr)
    {
        return false;
    }

    *active = gameState->ForgottenEngineReplicationHelper->ForgottenEngineState
        == SDK::ECrMegamachineState::Active;
    return true;
}

/** Finds the selected timeline record without adding or recreating a save entry. */
bool FE1Progression::ReadStationRecord(SDK::ACrGameStateBase* gameState,
    SDK::FMegamachineTimelineDeviceSaveData** record)
{
    if (record == nullptr || gameState == nullptr)
    {
        return false;
    }

    SDK::FGuid stationGuid{};
    stationGuid.A = static_cast<std::int32_t>(0xF1406BABu);
    stationGuid.B = static_cast<std::int32_t>(0x4354DEA6u);
    stationGuid.C = static_cast<std::int32_t>(0x91B4FA9Fu);
    stationGuid.D = static_cast<std::int32_t>(0xE5D0CD88u);
    auto entry = gameState->MegamachineTimelineDevices.Find(stationGuid, Replay::FacilityInspection::EqualGuid);
    if (entry == end(gameState->MegamachineTimelineDevices))
    {
        return false;
    }

    *record = &entry->Value();
    return true;
}

/** Limits replay card denial to the three FE1 card doors before powered entrance access. */
bool FE1Progression::ShouldRestrictRedKeycardShortcut(
    const SDK::ACrMegamachineDoor* door)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (door == nullptr || FacilityLifecycle::RuntimeSelf() == nullptr || !ReplayConfig::IsEnabled())
    {
        return false;
    }

#ifdef _DEBUG
    if (ReplayConfig::ReadDisableDoorResets(FacilityLifecycle::RuntimeSelf()))
    {
        return false;
    }
#endif

    SDK::UWorld* world = FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf());
    return IsRedKeycardShortcutGuid(door->Guid)
        && IsRedKeycardReplayArmed(world)
        && !IsControlCenterEntranceOpened(world);
#else
    (void)door;
    return false;
#endif
}

/** Matches the three verified FE1 RedKeycard shortcut and Tech Stations doors. */
bool FE1Progression::IsRedKeycardShortcutGuid(const SDK::FGuid& guid)
{
    return GetRedKeycardShortcutIndex(guid) >= 0;
}

/** Returns the fixed slot for one of the three exact FE1 RedKeycard door GUIDs.
 * @param guid Native persistent identity being matched.
 * @return Slot 0-2 for a selected door, or -1 when the GUID is unrelated.
 */
int32_t FE1Progression::GetRedKeycardShortcutIndex(const SDK::FGuid& guid)
{
    const std::uint32_t guidA = static_cast<std::uint32_t>(guid.A);
    const std::uint32_t guidB = static_cast<std::uint32_t>(guid.B);
    const std::uint32_t guidC = static_cast<std::uint32_t>(guid.C);
    const std::uint32_t guidD = static_cast<std::uint32_t>(guid.D);
    if (guidA == 0x53A59276u && guidB == 0x43619895u
            && guidC == 0x1A646899u && guidD == 0xF7910F14u)
    {
        return 0;
    }

    if (guidA == 0x67ADD916u && guidB == 0x471E88C5u
        && guidC == 0x31D60994u && guidD == 0xE42C44C0u)
    {
        return 1;
    }

    if (guidA == 0x7BAED904u && guidB == 0x4523A8E5u
        && guidC == 0x3011F4B5u && guidD == 0x162A6C87u)
    {
        return 2;
    }

    return -1;
}

/** Uses global Active and the local station record, without adding replay persistence. */
bool FE1Progression::IsRedKeycardReplayArmed(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto* gameState = world == nullptr ? nullptr
        : static_cast<SDK::ACrGameStateBase*>(world->GameState);
    SDK::FMegamachineTimelineDeviceSaveData* stationRecord = nullptr;
    bool globalActive = false;
    if (world == nullptr || world->NetDriver != nullptr || gameState == nullptr
        || gameState->Role != SDK::ENetRole::ROLE_Authority
        || !IsForgottenEngineActive(gameState, &globalActive) || !globalActive
        || !ReadStationRecord(gameState, &stationRecord) || stationRecord == nullptr)
    {
        return false;
    }

    const SDK::ECrMegamachineDeviceState state = stationRecord->State;
    const bool coreRequired = !stationRecord->bWasActivated
        && state == SDK::ECrMegamachineDeviceState::MissingParts
        && stationRecord->CurrentTime == 0.0f;
    const bool resetReady = stationRecord->bWasActivated
        && state == SDK::ECrMegamachineDeviceState::ReadyToStart
        && stationRecord->CurrentTime == 0.0f;
    const bool finaleInProgress = stationRecord->bWasActivated
        && (state == SDK::ECrMegamachineDeviceState::Starting
        || state == SDK::ECrMegamachineDeviceState::AlienFormDetected
        || state == SDK::ECrMegamachineDeviceState::Running);
    return coreRequired || resetReady || finaleInProgress;
#else
    (void)world;
    return false;
#endif
}

/** Reads the persistent historical-open bit, then the validated resident actor if needed. */
bool FE1Progression::IsControlCenterEntranceOpened(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto* gameState = world == nullptr ? nullptr
        : static_cast<SDK::ACrGameStateBase*>(world->GameState);
    if (gameState == nullptr)
    {
        return false;
    }

    SDK::FGuid entranceGuid{};
    entranceGuid.A = static_cast<std::int32_t>(0xE3981523u);
    entranceGuid.B = static_cast<std::int32_t>(0x4CA1BD94u);
    entranceGuid.C = static_cast<std::int32_t>(0x176167A4u);
    entranceGuid.D = static_cast<std::int32_t>(0x7100C537u);
    auto entry = gameState->MegamachineDoors.Find(entranceGuid, Replay::FacilityInspection::EqualGuid);
    if (entry != end(gameState->MegamachineDoors) && entry->Value().bWasOpened)
    {
        return true;
    }

    SDK::ACrMegamachineDoor* entrance = nullptr;
    bool wasOpened = false;
    return FindResidentPoweredEntrance(world, &entrance)
        && ReadLiveDoorWasOpened(entrance, &wasOpened) && wasOpened;
#else
    (void)world;
    return false;
#endif
}

/** Reads the matched live historical-open byte from a currently validated door actor.
 * @param door The borrowed actor returned by the resident FE1 lookup.
 * @param wasOpened Receives the native historical-open flag when the binding is valid.
 * @return True when the field contract is resolved and the value was read.
 */
bool FE1Progression::ReadLiveDoorWasOpened(
    const SDK::ACrMegamachineDoor* door, bool* wasOpened)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (door == nullptr || wasOpened == nullptr || door->Class == nullptr
        || !Replay::FacilityInspection::IsActorClass(door, "CrMegamachineDoor") || Replay::NativeApi::Functions().LiveDoorWasOpened.Offset < 0
        || Replay::NativeApi::Functions().LiveDoorWasOpened.Size != sizeof(bool)
        || static_cast<std::size_t>(Replay::NativeApi::Functions().LiveDoorWasOpened.Offset)
            > sizeof(SDK::ACrMegamachineDoor) - sizeof(bool))
    {
        return false;
    }

    const auto* actorBytes = reinterpret_cast<const std::uint8_t*>(door);
    const auto fieldOffset = static_cast<std::size_t>(Replay::NativeApi::Functions().LiveDoorWasOpened.Offset);
    *wasOpened = actorBytes[fieldOffset] != 0;
    return true;
#else
    (void)door;
    (void)wasOpened;
    return false;
#endif
}

#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
/** Reads persistent and live entrance evidence for one exact card decision without using it.
 * @param queriedDoor Exact native card door currently being validated by the existing hook.
 * @param restrictionActive The already-computed Replay decision, used only in diagnostics.
 * @param snapshot Receives scalar door and entrance state; no actor reference is retained.
 */
void FE1Progression::CollectRedKeycardDiagnosticEvidence(
    SDK::ACrMegamachineDoor* queriedDoor, bool restrictionActive,
    RedKeycardDiagnosticSnapshot* snapshot)
{
    if (queriedDoor == nullptr || snapshot == nullptr)
    {
        return;
    }

    snapshot->valid = true;
    snapshot->restrictionActive = restrictionActive;
    snapshot->queriedDoorState = static_cast<std::int8_t>(queriedDoor->GetState());
    SDK::UWorld* world = FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf());
    if (world == nullptr || world->GameState == nullptr)
    {
        return;
    }

    auto* gameState = static_cast<SDK::ACrGameStateBase*>(world->GameState);
    SDK::FGuid entranceGuid{};
    entranceGuid.A = static_cast<std::int32_t>(0xE3981523u);
    entranceGuid.B = static_cast<std::int32_t>(0x4CA1BD94u);
    entranceGuid.C = static_cast<std::int32_t>(0x176167A4u);
    entranceGuid.D = static_cast<std::int32_t>(0x7100C537u);
    auto entry = gameState->MegamachineDoors.Find(entranceGuid, Replay::FacilityInspection::EqualGuid);
    snapshot->persistentRecord = entry == end(gameState->MegamachineDoors) ? 0 : 1;
    if (entry != end(gameState->MegamachineDoors))
    {
        snapshot->savedWasOpened = entry->Value().bWasOpened ? 1 : 0;
    }

    SDK::ACrMegamachineDoor* entrance = nullptr;
    if (!FindResidentPoweredEntrance(world, &entrance))
    {
        snapshot->entranceActorResident = 0;
        return;
    }

    snapshot->entranceActorResident = 1;
    snapshot->entranceState = static_cast<std::int8_t>(entrance->GetState());
    bool liveWasOpened = false;
    if (ReadLiveDoorWasOpened(entrance, &liveWasOpened))
    {
        snapshot->liveWasOpened = liveWasOpened ? 1 : 0;
    }
}
#endif


#ifdef MODLOADER_CLIENT_BUILD
/** Finds the unique powered entrance only in its verified resident FE1 cell.
 * @param world Current authoritative world supplied by the existing hook path.
 * @param entrance Receives a borrowed actor pointer valid only for this call chain.
 * @return True only when exactly one matching actor is resident in the verified cell.
 */
bool FE1Progression::FindResidentPoweredEntrance(SDK::UWorld* world,
    SDK::ACrMegamachineDoor** entrance)
{
    SDK::UWorld* currentWorld = FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf());
    if (world == nullptr || world != currentWorld || entrance == nullptr)
    {
        return false;
    }

    *entrance = nullptr;
    std::size_t matches = 0;
    for (SDK::ULevel* level : world->Levels)
    {
        FindPoweredEntranceInLevel(world, level, entrance, &matches);
    }

    if (matches != 1)
    {
        *entrance = nullptr;
        return false;
    }

    return true;
}
#endif


#ifdef MODLOADER_CLIENT_BUILD
/** Confirms cell membership and actor identity before exposing a borrowed entrance pointer.
 * @param world Current world whose level list is inspected.
 * @param level One level already supplied by that world's loaded level array.
 * @param entrance Receives the exact matching actor if found.
 * @param matches Counts exact entrance GUID matches across inspected levels.
 */
void FE1Progression::FindPoweredEntranceInLevel(SDK::UWorld* world,
    SDK::ULevel* level, SDK::ACrMegamachineDoor** entrance, std::size_t* matches)
{
    std::string packageName;
    if (world == nullptr || level == nullptr || entrance == nullptr || matches == nullptr
        || !Replay::FacilityInspection::IsLevelResidentInWorld(world, level)
        || !Replay::FacilityInspection::GetLevelCellPackageName(level, &packageName)
        || packageName != "03JM1CC1FKTV1XF8LLAK33GZ6")
    {
        return;
    }

    SDK::FGuid entranceGuid{};
    entranceGuid.A = static_cast<std::int32_t>(0xE3981523u);
    entranceGuid.B = static_cast<std::int32_t>(0x4CA1BD94u);
    entranceGuid.C = static_cast<std::int32_t>(0x176167A4u);
    entranceGuid.D = static_cast<std::int32_t>(0x7100C537u);
    for (int32_t index = 0; index < level->Actors.Num(); ++index)
    {
        SDK::AActor* actor = level->Actors.operator[](index);
        if (actor == nullptr || actor->Class == nullptr
            || !Replay::FacilityInspection::IsActorClass(actor, "CrMegamachineDoor"))
        {
            continue;
        }

        auto* candidate = static_cast<SDK::ACrMegamachineDoor*>(actor);
        if (!Replay::FacilityInspection::EqualGuid(candidate->Guid, entranceGuid))
        {
            continue;
        }

        ++*matches;
        *entrance = candidate;
    }
}
#endif


#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
/** Emits one line per changed observation for the selected FE1 card door.
 * @param doorIndex Fixed slot corresponding to one of the three exact card-door GUIDs.
 * @param snapshot Scalar decision and state values to compare and report.
 */
void FE1Progression::ReportRedKeycardDiagnostic(int32_t doorIndex,
    const RedKeycardDiagnosticSnapshot& snapshot)
{
    if (doorIndex < 0 || doorIndex >= static_cast<int32_t>(_lastRedKeycardDiagnostics.size()))
    {
        return;
    }

    auto& previous = _lastRedKeycardDiagnostics[doorIndex];
    if (previous.valid && previous.restrictionActive == snapshot.restrictionActive
        && previous.persistentRecord == snapshot.persistentRecord
        && previous.savedWasOpened == snapshot.savedWasOpened
        && previous.entranceActorResident == snapshot.entranceActorResident
        && previous.liveWasOpened == snapshot.liveWasOpened
        && previous.entranceState == snapshot.entranceState
        && previous.queriedDoorState == snapshot.queriedDoorState
        && previous.nativeValidationCalled == snapshot.nativeValidationCalled
        && previous.nativeValidationResult == snapshot.nativeValidationResult)
    {
        return;
    }

    previous = snapshot;
    const char* doorGuids[]{
        "53A59276-43619895-1A646899-F7910F14",
        "67ADD916-471E88C5-31D60994-E42C44C0",
        "7BAED904-4523A8E5-3011F4B5-162A6C87"
    };
    LOG_INFO("Replay: FE1 RedKeycard decision door=%s replay=%s entrance-record=%d saved-bWasOpened=%d entrance-resident=%d live-bWasOpened=%d entrance-state=%d queried-door-state=%d native-validation=%s result=%d",
        doorGuids[doorIndex], snapshot.restrictionActive ? "denied" : "forwarded",
        snapshot.persistentRecord, snapshot.savedWasOpened,
        snapshot.entranceActorResident, snapshot.liveWasOpened,
        snapshot.entranceState, snapshot.queriedDoorState,
        snapshot.nativeValidationCalled == 1 ? "forwarded" : "not-called",
        snapshot.nativeValidationResult);
}
#endif


#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
/** Clears and invalidates the pending native creation timer for an exact Debug target. */
void FE1Progression::SuppressNonEventSpawner(SDK::ACrAISpawner* spawner, SDK::UWorld* world,
    const SDK::FGuid& spawnerGuid)
{
    if (!FE1SpawnerCatalog::IsNonFinaleAlienSpawnerGuid(static_cast<std::uint32_t>(spawnerGuid.A),
        static_cast<std::uint32_t>(spawnerGuid.B), static_cast<std::uint32_t>(spawnerGuid.C),
        static_cast<std::uint32_t>(spawnerGuid.D)) || world == nullptr || world != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || world->NetDriver != nullptr || spawner->Role != SDK::ENetRole::ROLE_Authority
        || !Replay::FacilityInspection::IsActorClass(spawner, "AbstractMassEnemySpawner") || !ReplayConfig::IsEnabled()
        || !ReplayConfig::ReadDisableCommonAliens(FacilityLifecycle::RuntimeSelf()))
    {
        return;
    }

    auto& timer = static_cast<SDK::AAbstractMassEnemySpawner*>(spawner)->CreateMassEntityTimer;
    if (timer.Handle == 0)
    {
        return;
    }
    void* manager = Replay::NativeApi::Functions().GetWorldTimerManager(world);
    if (manager != nullptr && Replay::NativeApi::Functions().FindTimer(manager, timer) != nullptr)
    {
        Replay::NativeApi::Functions().ClearTimer(manager, timer);
        timer.Handle = 0;
        if (!_debugSuppressionReported)
        {
            _debugSuppressionReported = true;
            LOG_INFO("Replay: Debug alien suppression effective; cancelled the first native creation timer for a verified non-finale FE1 spawner; all 110 verified non-finale targets are eligible and timeline-owned finale targets remain excluded");
        }
    }
}
#endif


/** Observes one native spawner after checking class, admitted world, and bounds. */
void FE1Progression::ObserveFacilitySpawnerBeginPlay(SDK::AActor* actor)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (!Replay::FacilityInspection::IsActorClass(actor, "CrAISpawner"))
    {
        return;
    }

    SDK::ULevel* actorLevel = actor->GetLevel();
    if (actorLevel == nullptr)
    {
        return;
    }

    auto* spawner = static_cast<SDK::ACrAISpawner*>(actor);
    SDK::FGuid spawnerGuid{};
    if (!Replay::FacilityInspection::ReadSpawnerGuid(spawner, &spawnerGuid))
    {
        return;
    }

    SDK::UWorld* actorWorld = actorLevel->OwningWorld;
#ifdef _DEBUG
    SuppressNonEventSpawner(spawner, actorWorld, spawnerGuid);
#endif
    if (facilityState.PendingRearmWorld != nullptr && actorWorld == facilityState.PendingRearmWorld
        && FE1SpawnerCatalog::ContainsGuid(static_cast<std::uint32_t>(spawnerGuid.A),
            static_cast<std::uint32_t>(spawnerGuid.B), static_cast<std::uint32_t>(spawnerGuid.C),
            static_cast<std::uint32_t>(spawnerGuid.D)))
    {
        RecordObservedSpawnerGuid(spawnerGuid);
    }

    ObserveEligibleSpawner(actor, actorWorld, spawnerGuid);
#else
    (void)actor;
#endif
}

#ifdef MODLOADER_CLIENT_BUILD
void FE1Progression::ObserveEligibleSpawner(SDK::AActor* actor, SDK::UWorld* actorWorld,
    const SDK::FGuid& spawnerGuid)
{
    const auto& facilityState = FE1Facility::RuntimeState();
    if (facilityState.EligibleWorld == nullptr
        || facilityState.EligibleWorld != FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf())
        || actorWorld != facilityState.EligibleWorld || !Replay::FE1Facility::ContainsActor(actor))
    {
        return;
    }

    ObserveUnresolvedIdentity(actor, spawnerGuid);
    ObserveResetSpawnerBeginPlay(actor, spawnerGuid);

    if (FE1SpawnerCatalog::ContainsGuid(static_cast<std::uint32_t>(spawnerGuid.A),
        static_cast<std::uint32_t>(spawnerGuid.B), static_cast<std::uint32_t>(spawnerGuid.C),
        static_cast<std::uint32_t>(spawnerGuid.D)) && !HasObservedSpawnerGuid(spawnerGuid))
    {
        RecordObservedSpawnerGuid(spawnerGuid);
    }
}
#endif

/** Logs the exact unresolved B vent and unattributed GUID as independent observations. */
void FE1Progression::ObserveUnresolvedIdentity(SDK::AActor* actor,
    const SDK::FGuid& spawnerGuid)
{
    const std::string actorName = actor->GetName();
    const bool isUnresolvedBVent = actorName.find(
        "BP_FE_MAILS_B_Vent_C_UAID_D85ED32CC0E6A92F02") != std::string::npos
        && actorName.find("_1167850435") != std::string::npos;
    SDK::FGuid unresolvedObservedGuid{};
    unresolvedObservedGuid.A = static_cast<std::int32_t>(0x0946DCBFu);
    unresolvedObservedGuid.B = static_cast<std::int32_t>(0x419A5747u);
    unresolvedObservedGuid.C = static_cast<std::int32_t>(0x504321A5u);
    unresolvedObservedGuid.D = static_cast<std::int32_t>(0xF862CC2Bu);
    const bool hasUnattributedObservedGuid = Replay::FacilityInspection::EqualGuid(spawnerGuid, unresolvedObservedGuid);
    if (!isUnresolvedBVent && !hasUnattributedObservedGuid)
    {
        return;
    }

    const SDK::FVector location = actor->RootComponent == nullptr
        ? SDK::FVector{} : actor->RootComponent->K2_GetComponentLocation();
    LOG_INFO("Replay: incidental %s observation actor=%s native-guid=%08X-%08X-%08X-%08X position=(%.1f,%.1f,%.1f); records are not assumed related",
        isUnresolvedBVent ? "authored-B-vent" : "unattributed-GUID",
        actor->GetFullName().c_str(), static_cast<unsigned int>(spawnerGuid.A),
        static_cast<unsigned int>(spawnerGuid.B), static_cast<unsigned int>(spawnerGuid.C),
        static_cast<unsigned int>(spawnerGuid.D), location.X, location.Y, location.Z);
}

/** Reports original native spawner initialization state only for successfully reset GUIDs. */
void FE1Progression::ObserveResetSpawnerBeginPlay(SDK::AActor* actor,
    const SDK::FGuid& spawnerGuid)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    if (!facilityState.ResetBatchApplied || !WasResetSpawnerGuid(spawnerGuid)
        || !Replay::FacilityInspection::IsActorClass(actor, "MassEnemyAiSpawner"))
    {
        return;
    }

    auto* massSpawner = static_cast<SDK::AMassEnemyAiSpawner*>(actor);
    const SDK::FVector location = actor->RootComponent == nullptr
        ? SDK::FVector{} : actor->RootComponent->K2_GetComponentLocation();
    LOG_INFO("Replay: reset spawner native BeginPlay identity=%s guid=%08X-%08X-%08X-%08X state=%d active=%d spawned=%d location=(%.1f,%.1f,%.1f)",
        actor->GetFullName().c_str(), static_cast<unsigned int>(spawnerGuid.A),
        static_cast<unsigned int>(spawnerGuid.B), static_cast<unsigned int>(spawnerGuid.C),
        static_cast<unsigned int>(spawnerGuid.D), static_cast<int>(massSpawner->SpawnerState),
        massSpawner->ActiveEntitiesCount, massSpawner->SpawnedEntitiesCount,
        location.X, location.Y, location.Z);
}

/** Adds copied GUID words once without retaining the actor or a native container iterator. */
void FE1Progression::RecordObservedSpawnerGuid(const SDK::FGuid& spawnerGuid)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    const std::array<std::uint32_t, 4> words{
        static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
        static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
    if (std::find(facilityState.ObservedSpawnerGuids.begin(), facilityState.ObservedSpawnerGuids.end(), words)
        == facilityState.ObservedSpawnerGuids.end())
    {
        facilityState.ObservedSpawnerGuids.push_back(words);
    }
}

/** Checks whether this GUID has already been reported during the admitted world. */
bool FE1Progression::HasObservedSpawnerGuid(const SDK::FGuid& spawnerGuid)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    const std::array<std::uint32_t, 4> words{
        static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
        static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
    return std::find(facilityState.ObservedSpawnerGuids.begin(), facilityState.ObservedSpawnerGuids.end(), words)
        != facilityState.ObservedSpawnerGuids.end();
}

/** Checks copied native GUID words selected by the batch that actually completed. */
bool FE1Progression::WasResetSpawnerGuid(const SDK::FGuid& spawnerGuid)
{
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    const std::array<std::uint32_t, 4> words{
        static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
        static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
    return std::find(facilityState.ResetSpawnerGuids.begin(), facilityState.ResetSpawnerGuids.end(), words)
        != facilityState.ResetSpawnerGuids.end();
}

/** Marks this save's current world for one completed-state admission check. */
void FE1Progression::MarkSaveLoadRearmPending()
{
#ifdef MODLOADER_CLIENT_BUILD
    auto& facilityState = Replay::FE1Facility::RuntimeState();
    const auto request = Replay::FacilityLifecycle::MarkSaveLoaded(
        Replay::FE1Facility::RuntimeState(), FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf()));
    if (request == Replay::SaveLoadAdmission::OrdinaryAttempted)
    {
        LOG_INFO("Replay: FE ordinary-spawner proof already attempted for this loaded world");
        return;
    }

    if (request == Replay::SaveLoadAdmission::FinaleAttempted)
    {
        LOG_INFO("Replay: FE finale replay already attempted for this loaded world");
        return;
    }

    if (facilityState.SaveLoadRearmPending)
    {
        LOG_INFO("Replay: FE ordinary-spawner proof request pending experience initialization");
    }
    else
    {
        LOG_WARN("Replay: FE ordinary-spawner proof not admitted; current world unavailable");
    }
#endif
}

/** Cancels pending or admitted state when its exact world ends. */
void FE1Progression::CancelSaveLoadRearm(SDK::UWorld* world)
{
    Replay::FacilityLifecycle::Cancel(Replay::FE1Facility::RuntimeState(), world);
}

#ifdef MODLOADER_CLIENT_BUILD
/** Supplies existing FE1 selections and progression verification to the native batch operation. */
Replay::SpawnerRegeneration FE1Progression::OrdinarySpawnerOperations()
{
    return SpawnerRegeneration(FacilityLifecycle::RuntimeSelf(), ResetPlan().Spawners);
}
#endif


}
