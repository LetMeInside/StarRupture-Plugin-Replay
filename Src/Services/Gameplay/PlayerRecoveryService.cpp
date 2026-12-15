/** Implements one-shot, authority-gated recovery through the native actor teleport contract. */
#include "PlayerRecoveryService.h"

#include "Facilities/FacilityDefinition.h"
#include "Native/NativeApi.h"
#include "Config/Config.h"
#include "Services/Facility/FacilityInspection.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/Facility/FacilityOccupancy.h"
#include "Services/GameplayAuthorityService.h"
#include "Services/Gameplay/PlayerRestorationService.h"
#include "plugin_helpers.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "CoreUObject_classes.hpp"
#include "CoreUObject_structs.hpp"
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "Engine_classes.hpp"
#include "Engine_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
#ifdef _DEBUG
namespace
{
struct RecoveryDeferral
{
    std::uint64_t Controller;
    const char* Reason;
};

std::vector<RecoveryDeferral> RecoveryDeferrals;

/** Logs only changes to the blocking reason for a pending controller. */
bool LogRecoveryDeferral(std::uint64_t controller, const char* reason)
{
    const auto found = std::find_if(RecoveryDeferrals.begin(), RecoveryDeferrals.end(),
        [controller](const RecoveryDeferral& item) { return item.Controller == controller; });
    if (found != RecoveryDeferrals.end())
    {
        if (std::strcmp(found->Reason, reason) == 0)
        {
            return false;
        }
        found->Reason = reason;
    }
    else
    {
        RecoveryDeferrals.push_back({ controller, reason });
    }
    LOG_INFO("Replay: reconnect recovery deferred controller-id=%llu reason=%s",
        static_cast<unsigned long long>(controller), reason);
    return true;
}

/** Drops diagnostic state when a candidate retires. */
void ClearRecoveryDeferral(std::uint64_t controller)
{
    RecoveryDeferrals.erase(std::remove_if(RecoveryDeferrals.begin(), RecoveryDeferrals.end(),
        [controller](const RecoveryDeferral& item) { return item.Controller == controller; }),
        RecoveryDeferrals.end());
}
}
#endif

PlayerRecoveryPolicy PlayerRecoveryService::_policy{};
SDK::UWorld* PlayerRecoveryService::_world = nullptr;
std::uint64_t PlayerRecoveryService::_worldLoadIdentity = 0;

void PlayerRecoveryService::OnPlayerJoined(void* playerController, SDK::UWorld* world,
    std::uint64_t worldLoadIdentity)
{
    if (world != nullptr && worldLoadIdentity != 0
        && (_world != world || _worldLoadIdentity != worldLoadIdentity))
    {
        _policy.Clear();
#ifdef _DEBUG
        RecoveryDeferrals.clear();
#endif
        _world = world;
        _worldLoadIdentity = worldLoadIdentity;
    }

    const auto identity = reinterpret_cast<std::uintptr_t>(playerController);
    (void)_policy.Arm(identity);
}

void PlayerRecoveryService::OnPlayerLeft(void* playerController)
{
    _policy.Retire(reinterpret_cast<std::uintptr_t>(playerController));
#ifdef _DEBUG
    ClearRecoveryDeferral(reinterpret_cast<std::uintptr_t>(playerController));
#endif
}

void PlayerRecoveryService::OnWorldEnding(SDK::UWorld* world)
{
    if (world == nullptr || world == _world)
    {
        _policy.Clear();
#ifdef _DEBUG
        RecoveryDeferrals.clear();
#endif
        _world = nullptr;
        _worldLoadIdentity = 0;
    }
}

void PlayerRecoveryService::Shutdown()
{
    _policy.Clear();
#ifdef _DEBUG
    RecoveryDeferrals.clear();
#endif
    _world = nullptr;
    _worldLoadIdentity = 0;
}

bool PlayerRecoveryService::Observe(SDK::UWorld* world, std::uint64_t worldLoadIdentity,
    const AggregateOccupancySnapshot& snapshot,
    const PlayerRecoveryDefinition* definition)
{
    if (!ReplayConfig::IsEnabled() || world == nullptr || worldLoadIdentity == 0 || definition == nullptr)
    {
        return false;
    }

    if (_world == nullptr)
    {
        _world = world;
        _worldLoadIdentity = worldLoadIdentity;
    }
    else if (_world != world || _worldLoadIdentity != worldLoadIdentity)
    {
        _policy.Clear();
#ifdef _DEBUG
        RecoveryDeferrals.clear();
#endif
        _world = world;
        _worldLoadIdentity = worldLoadIdentity;
        return false;
    }

    bool relocated = false;
    std::size_t pendingIndex = 0;
    while (pendingIndex < _policy.PendingControllers().size())
    {
        const std::uint64_t controllerIdentity = _policy.PendingControllers()[pendingIndex];
        const auto participant = std::find_if(snapshot.Participants.begin(),
            snapshot.Participants.end(), [controllerIdentity](const ParticipantOccupancy& candidate)
            {
                return candidate.ParticipantIdentity == controllerIdentity;
            });
        if (participant == snapshot.Participants.end())
        {
            ++pendingIndex;
            continue;
        }

        const ParticipantOccupancy candidate = *participant;
        SDK::UFunction* teleportFunction = nullptr;
        const PlayerRecoveryCandidateDecision decision = EvaluateCandidate(
            world, *definition, candidate, &teleportFunction);
        if (decision == PlayerRecoveryCandidateDecision::Defer)
        {
            ++pendingIndex;
            continue;
        }

#ifdef _DEBUG
        ClearRecoveryDeferral(controllerIdentity);
#endif
        (void)_policy.Consume(controllerIdentity);
        if (decision == PlayerRecoveryCandidateDecision::Relocate)
        {
            SDK::USceneComponent* root = (*NativeApi::Functions().Mapped.ActorRootComponent.In(
                candidate.Pawn));
            const SDK::FRotator rotation = root->K2_GetComponentRotation();
            relocated = RelocatePlayer(candidate.Pawn, *definition, root, rotation,
                teleportFunction) || relocated;
        }
    }

    return relocated;
}

/** Finds one exact exit GUID and verifies its authored target cell is resident. */
bool PlayerRecoveryService::FindExitDoor(SDK::UWorld* world,
    const PlayerRecoveryDefinition& definition, SDK::ACrMegamachineDoor** door,
    bool* destinationLevelResident)
{
    if (door == nullptr || destinationLevelResident == nullptr || world == nullptr
        || FacilityInspection::CurrentWorld(FacilityLifecycle::RuntimeSelf()) != world)
    {
        return false;
    }

    *door = nullptr;
    *destinationLevelResident = false;
    SDK::FGuid expectedGuid{};
    expectedGuid.A = static_cast<std::int32_t>(definition.ExitDoorGuid[0]);
    expectedGuid.B = static_cast<std::int32_t>(definition.ExitDoorGuid[1]);
    expectedGuid.C = static_cast<std::int32_t>(definition.ExitDoorGuid[2]);
    expectedGuid.D = static_cast<std::int32_t>(definition.ExitDoorGuid[3]);
    std::size_t matches = 0;
    bool matchedCell = false;
    for (SDK::ULevel* level : (*NativeApi::Functions().Mapped.WorldLevels.In(world)))
    {
        if (!FacilityInspection::IsLevelResidentInWorld(world, level))
        {
            continue;
        }

        std::string cellName;
        const bool hasCellName = FacilityInspection::GetLevelCellPackageName(level, &cellName);
        const auto* actors = NativeApi::Functions().LevelActorsField.In(level);
        if (actors == nullptr)
        {
            continue;
        }

        for (std::int32_t index = 0; index < actors->Num(); ++index)
        {
            SDK::AActor* actor = actors->operator[](index);
            if (actor == nullptr || actor->Class == nullptr
                || !FacilityInspection::IsActorClass(actor, "CrMegamachineDoor"))
            {
                continue;
            }

            auto* candidate = static_cast<SDK::ACrMegamachineDoor*>(actor);
            if (!FacilityInspection::EqualGuid(candidate->Guid, expectedGuid))
            {
                continue;
            }

            ++matches;
            *door = candidate;
            matchedCell = hasCellName && cellName == definition.ExitDoorCell;
        }
    }

    if (matches != 1 || !matchedCell)
    {
        *door = nullptr;
        return false;
    }

    *destinationLevelResident = true;
    return true;
}

/** Admits only the exact pending participant after complete native ownership and root evidence. */
PlayerRecoveryCandidateDecision PlayerRecoveryService::EvaluateCandidate(SDK::UWorld* world,
    const PlayerRecoveryDefinition& definition,
    const ParticipantOccupancy& participant, SDK::UFunction** teleportFunction)
{
    SDK::APlayerController* controller = participant.Controller;
    SDK::AActor* pawn = participant.Pawn;
    SDK::AGameStateBase* gameState = world != nullptr
        ? (*NativeApi::Functions().Mapped.WorldGameState.In(world)) : nullptr;
    if (!FacilityOccupancy::IsCurrentParticipant(world, gameState, controller)
        || controller == nullptr || pawn == nullptr
        || reinterpret_cast<std::uintptr_t>(controller) != participant.ParticipantIdentity
        || reinterpret_cast<std::uintptr_t>(pawn) != participant.PawnIdentity
        || (*NativeApi::Functions().Mapped.ControllerPawn.In(controller)) != pawn
        || (*NativeApi::Functions().Mapped.ControllerPlayerState.In(controller)) == nullptr)
    {
#ifdef _DEBUG
        LogRecoveryDeferral(participant.ParticipantIdentity, "controller/player-state/pawn ownership unresolved");
#endif
        return PlayerRecoveryCandidateDecision::Defer;
    }

    SDK::USceneComponent* root = (*NativeApi::Functions().Mapped.ActorRootComponent.In(pawn));
    if (root == nullptr)
    {
#ifdef _DEBUG
        LogRecoveryDeferral(participant.ParticipantIdentity, "root component unavailable");
#endif
        return PlayerRecoveryCandidateDecision::Defer;
    }

    const SDK::FVector rootPosition = root->K2_GetComponentLocation();
    double alignedU = 0.0;
    double alignedV = 0.0;
    const bool rootPositionKnown = std::isfinite(rootPosition.X)
        && std::isfinite(rootPosition.Y) && std::isfinite(rootPosition.Z);
    const bool insideRegion = rootPositionKnown && PlayerRecoveryPolicy::Contains(definition,
        rootPosition.X, rootPosition.Y, rootPosition.Z, &alignedU, &alignedV);

    SDK::ACrMegamachineDoor* exitDoor = nullptr;
    bool destinationLevelResident = false;
    const bool exitResolved = FindExitDoor(world, definition, &exitDoor,
        &destinationLevelResident);
    const std::int32_t exitStateValue = exitResolved
        ? static_cast<std::int32_t>(exitDoor->GetState()) : -1;
    PlayerRecoveryDoorEvidence doorEvidence = PlayerRecoveryDoorEvidence::Unknown;
    if (exitResolved && exitStateValue
        == static_cast<std::int32_t>(SDK::EDoorState::NoPower))
    {
        doorEvidence = PlayerRecoveryDoorEvidence::NoPower;
    }
    else if (exitResolved && exitStateValue >= static_cast<std::int32_t>(SDK::EDoorState::Opened)
        && exitStateValue <= static_cast<std::int32_t>(SDK::EDoorState::Locked))
    {
        doorEvidence = PlayerRecoveryDoorEvidence::Other;
    }

    PlayerRecoveryEvidence evidence{};
    evidence.AuthoritativeWorld = GameplayAuthorityService::AllowsGameplayMutation(world);
    evidence.RestorationComplete = PlayerRestorationService::IsRestoredForController(controller, pawn);
    evidence.SavedFacilityArrival =
        PlayerRestorationService::HasArrivedAtSavedFacilityDestination(controller, pawn);
    evidence.RootPositionKnown = rootPositionKnown;
    evidence.InsideRegion = insideRegion;
    evidence.DestinationLevelResident = destinationLevelResident;
    evidence.Door = doorEvidence;
    const PlayerRecoveryCandidateDecision decision = PlayerRecoveryPolicy::Decide(evidence);
    if (decision != PlayerRecoveryCandidateDecision::Relocate)
    {
#ifdef _DEBUG
        if (decision == PlayerRecoveryCandidateDecision::Defer)
        {
            const char* reason = !evidence.RestorationComplete && !evidence.SavedFacilityArrival
                ? "saved facility arrival or restoration evidence unresolved"
                : !rootPositionKnown ? "root position unavailable"
                : doorEvidence == PlayerRecoveryDoorEvidence::Unknown ? "exact exit door unresolved"
                : "destination cell not resident";
            if (LogRecoveryDeferral(participant.ParticipantIdentity, reason))
            {
                LOG_INFO("Replay: reconnect recovery evidence controller=%p pawn=%p restoration=%s saved-arrival=%s root-known=%s inside=%s door=%s actual-state=%d target-cell=%s",
                    controller, pawn, evidence.RestorationComplete ? "yes" : "no",
                    evidence.SavedFacilityArrival ? "yes" : "no", rootPositionKnown ? "yes" : "no",
                    insideRegion ? "yes" : "no",
                    doorEvidence == PlayerRecoveryDoorEvidence::Unknown ? "unknown"
                        : doorEvidence == PlayerRecoveryDoorEvidence::NoPower ? "NoPower" : "other",
                    exitStateValue, destinationLevelResident ? "resident" : "unresolved");
            }
        }
#endif
        return decision;
    }

    *teleportFunction = NativeApi::ResolveActorTeleport(pawn);
    if (*teleportFunction == nullptr)
    {
#ifdef _DEBUG
        LogRecoveryDeferral(participant.ParticipantIdentity, "K2_TeleportTo reflected function unavailable");
#endif
        return PlayerRecoveryCandidateDecision::Defer;
    }

#ifdef _DEBUG
    LOG_INFO("Replay: reconnect recovery admitted controller=%p pawn=%p exit=NoPower root=(%.3f,%.3f,%.3f) aligned=(%.3f,%.3f)",
        controller, pawn, rootPosition.X, rootPosition.Y, rootPosition.Z, alignedU, alignedV);
#endif
    return PlayerRecoveryCandidateDecision::Relocate;
}

/** Uses mapped native parameters and validates the resulting root transform. */
bool PlayerRecoveryService::RelocatePlayer(SDK::AActor* pawn,
    const PlayerRecoveryDefinition& definition, SDK::USceneComponent* root,
    const SDK::FRotator& originalRotation, SDK::UFunction* teleportFunction)
{
    if (pawn == nullptr || root == nullptr || teleportFunction == nullptr)
    {
#ifdef _DEBUG
        LOG_INFO("Replay: reconnect recovery relocation outcome=ambiguous preflight identity changed; candidate consumed");
#endif
        return false;
    }

    SDK::FVector destination{};
    destination.X = definition.DestinationX;
    destination.Y = definition.DestinationY;
    destination.Z = definition.DestinationZ;
#ifdef _DEBUG
    LOG_INFO("Replay: reconnect recovery native teleport entering pawn=%p destination=(%.3f,%.3f,%.3f)",
        pawn, destination.X, destination.Y, destination.Z);
#endif
    bool nativeResult = false;
    try
    {
        if (!NativeApi::InvokeActorTeleport(pawn, teleportFunction, destination, originalRotation, &nativeResult))
        {
#ifdef _DEBUG
            LOG_INFO("Replay: reconnect recovery K2_TeleportTo mapped invocation failed");
#endif
            return false;
        }
    }
    catch (...)
    {
#ifdef _DEBUG
        LOG_INFO("Replay: reconnect recovery relocation outcome=ambiguous native-exception; candidate consumed");
#endif
        return false;
    }

#ifdef _DEBUG
    LOG_INFO("Replay: reconnect recovery native teleport returned result=%s pawn=%p",
        nativeResult ? "true" : "false", pawn);
#endif
    const auto* currentRootField = NativeApi::Functions().Mapped.ActorRootComponent.In(pawn);
    if (currentRootField == nullptr || *currentRootField != root)
    {
#ifdef _DEBUG
        LOG_INFO("Replay: reconnect recovery relocation outcome=ambiguous root-component changed; candidate consumed");
#endif
        return false;
    }

    const SDK::FVector actualPosition = root->K2_GetComponentLocation();
    const SDK::FRotator actualRotation = root->K2_GetComponentRotation();
    const double positionError = (std::max)(
        (std::max)(std::abs(actualPosition.X - destination.X),
            std::abs(actualPosition.Y - destination.Y)),
        std::abs(actualPosition.Z - destination.Z));
    const double rotationError = (std::max)(
        (std::max)(std::abs(actualRotation.Pitch - originalRotation.Pitch),
            std::abs(actualRotation.Yaw - originalRotation.Yaw)),
        std::abs(actualRotation.Roll - originalRotation.Roll));
    const bool positionKnown = std::isfinite(actualPosition.X)
        && std::isfinite(actualPosition.Y) && std::isfinite(actualPosition.Z);
    const bool rotationKnown = std::isfinite(actualRotation.Pitch)
        && std::isfinite(actualRotation.Yaw) && std::isfinite(actualRotation.Roll);
    const bool completed = nativeResult && positionKnown && rotationKnown
        && positionError <= 2.0 && rotationError <= 0.01;
#ifdef _DEBUG
    LOG_INFO("Replay: reconnect recovery relocation native-result=%s validated=%s actual=(%.3f,%.3f,%.3f) position-error=%.3f rotation-error=%.4f",
        nativeResult ? "true" : "false", completed ? "yes" : "no",
        actualPosition.X, actualPosition.Y, actualPosition.Z, positionError, rotationError);
#endif
    return completed;
}
}
