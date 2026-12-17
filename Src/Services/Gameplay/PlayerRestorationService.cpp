/** Observes native login and keeps saved-position restoration fail-closed until qualified. */
#include "PlayerRestorationService.h"
#include "Services/Diagnostics/DebugPerformanceInstrumentation.h"
#include "PlayerRestorationWorldPolicy.h"

#include <algorithm>
#include <cmath>
#include "Facilities/FE1/FE1Facility.h"

#ifdef _DEBUG
#include "Facilities/FE1/FE1PlayerRecoveryCatalog.h"
#include "Services/Gameplay/PlayerRecoveryPolicy.h"
#include <chrono>
#include <cstdio>
#include <utility>
#endif

#include "Services/GameplayAuthorityService.h"
#include "plugin_helpers.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
IPluginSelf* PlayerRestorationService::_self = nullptr;
namespace
{
thread_local SDK::ACrCharacterPlayerBase* LoadingCharacter = nullptr;

/** Restores the outer context if native loading reenters. */
struct CharacterLoadScope
{
    SDK::ACrCharacterPlayerBase* Previous;
    explicit CharacterLoadScope(SDK::ACrCharacterPlayerBase* character)
        : Previous(LoadingCharacter) { LoadingCharacter = character; }
    ~CharacterLoadScope() { LoadingCharacter = Previous; }
};
}
HookHandle PlayerRestorationService::_hook = nullptr;
HookHandle PlayerRestorationService::_savedDataHook = nullptr;
HookHandle PlayerRestorationService::_preLoginHook = nullptr;
HookHandle PlayerRestorationService::_connectionCleanUpHook = nullptr;
NativeApi::GetCharacterPlayerSaveDataFunction PlayerRestorationService::_originalSavedData = nullptr;
NativeApi::LoadPlayerCharacterDataFunction PlayerRestorationService::_original = nullptr;
NativeApi::PreLoginAsyncFunction PlayerRestorationService::_originalPreLoginAsync = nullptr;
NativeApi::NetConnectionCleanUpFunction
    PlayerRestorationService::_originalNetConnectionCleanUp = nullptr;
SDK::UWorld* PlayerRestorationService::_world = nullptr;
std::vector<PlayerRestorationService::PendingPosition> PlayerRestorationService::_pendingPositionPawns{};
std::vector<PlayerRestorationService::PendingController>
    PlayerRestorationService::_pendingControllers{};
ConnectionAdmissionPolicy PlayerRestorationService::_connectionPolicy{};
#ifdef _DEBUG
std::atomic<std::uint64_t> PlayerRestorationService::_nextDebugId{ 1 };
std::vector<PlayerRestorationService::DebugAdmission>
    PlayerRestorationService::_debugAdmissions{};
std::vector<PlayerRestorationService::DebugPawn> PlayerRestorationService::_debugPawns{};
#endif

/** Initializes owned evidence and installs required native observers before occupancy is evaluated. */
bool PlayerRestorationService::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Hooks == nullptr
        || self->hooks->Hooks->Install == nullptr || self->hooks->Hooks->Remove == nullptr
        || !NativeApi::IsReady() || NativeApi::Functions().GetCharacterPlayerSaveData == nullptr
        || NativeApi::Functions().LoadPlayerCharacterData == nullptr
        || NativeApi::Functions().PreLoginAsync == nullptr
        || NativeApi::Functions().NetConnectionCleanUp == nullptr)
    {
        return false;
    }

    _self = self;
    _world = nullptr;
    _pendingPositionPawns.clear();
    _pendingControllers.clear();
    _connectionPolicy.Clear();
#ifdef _DEBUG
    _nextDebugId.store(1);
    _debugAdmissions.clear();
    _debugPawns.clear();
#endif
    if (!InstallNativeHooks(self))
    {
        Shutdown();
        LOG_ERROR("Replay: native login and restoration observer installation failed");
        return false;
    }
    LOG_INFO("Replay: Login observers installed, saved position readiness remains fail closed");
    return true;
}

/** Installs each required function hook and leaves partial-install cleanup to Shutdown. */
bool PlayerRestorationService::InstallNativeHooks(IPluginSelf* self)
{
    _original = nullptr;
    _hook = self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(NativeApi::Functions().LoadPlayerCharacterData),
        reinterpret_cast<void*>(&LoadPlayerCharacterDataDetour),
        reinterpret_cast<void**>(&_original));
    if (_hook == nullptr || _original == nullptr)
    {
        return false;
    }

    _savedDataHook = self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(NativeApi::Functions().GetCharacterPlayerSaveData),
        reinterpret_cast<void*>(&GetCharacterPlayerSaveDataDetour),
        reinterpret_cast<void**>(&_originalSavedData));
    if (_savedDataHook == nullptr || _originalSavedData == nullptr)
    {
        return false;
    }

    _preLoginHook = self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(NativeApi::Functions().PreLoginAsync),
        reinterpret_cast<void*>(&PreLoginAsyncDetour),
        reinterpret_cast<void**>(&_originalPreLoginAsync));
    if (_preLoginHook == nullptr || _originalPreLoginAsync == nullptr)
    {
        return false;
    }

    _connectionCleanUpHook = self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(NativeApi::Functions().NetConnectionCleanUp),
        reinterpret_cast<void*>(&NetConnectionCleanUpDetour),
        reinterpret_cast<void**>(&_originalNetConnectionCleanUp));
    if (_connectionCleanUpHook == nullptr || _originalNetConnectionCleanUp == nullptr)
    {
        return false;
    }

    return true;
}

/** Removes the native hook before dropping its trampoline and borrowed pawn state. */
void PlayerRestorationService::Shutdown()
{
    if (_hook != nullptr && _self != nullptr && _self->hooks != nullptr
        && _self->hooks->Hooks != nullptr && _self->hooks->Hooks->Remove != nullptr)
    {
        _self->hooks->Hooks->Remove(_hook);
    }
    if (_savedDataHook != nullptr && _self != nullptr && _self->hooks != nullptr
        && _self->hooks->Hooks != nullptr && _self->hooks->Hooks->Remove != nullptr)
    {
        _self->hooks->Hooks->Remove(_savedDataHook);
    }
    if (_preLoginHook != nullptr && _self != nullptr && _self->hooks != nullptr
        && _self->hooks->Hooks != nullptr && _self->hooks->Hooks->Remove != nullptr)
    {
        _self->hooks->Hooks->Remove(_preLoginHook);
    }
    if (_connectionCleanUpHook != nullptr && _self != nullptr && _self->hooks != nullptr
        && _self->hooks->Hooks != nullptr && _self->hooks->Hooks->Remove != nullptr)
    {
        _self->hooks->Hooks->Remove(_connectionCleanUpHook);
    }

    _hook = nullptr;
    _savedDataHook = nullptr;
    _originalSavedData = nullptr;
    _preLoginHook = nullptr;
    _connectionCleanUpHook = nullptr;
    _original = nullptr;
    _originalPreLoginAsync = nullptr;
    _originalNetConnectionCleanUp = nullptr;
#ifdef _DEBUG
    if (!_debugAdmissions.empty() || !_debugPawns.empty())
    {
        LOG_INFO("Replay: Player restoration service shutting down: pendingAdmissions = %zu, pendingControllers = %zu, pendingPawns = %zu",
            _connectionPolicy.PendingAttemptCount(reinterpret_cast<std::uintptr_t>(_world)),
            _pendingControllers.size(), _pendingPositionPawns.size());
    }
#endif
    _self = nullptr;
    _world = nullptr;
    _pendingPositionPawns.clear();
    _pendingControllers.clear();
    _connectionPolicy.Clear();
#ifdef _DEBUG
    _debugAdmissions.clear();
    _debugPawns.clear();
#endif
}

/** Transfers remote admission to a controller barrier and leaves local players connection-free. */
void PlayerRestorationService::OnPlayerJoined(void* playerController, SDK::UWorld* world)
{
    auto* controller = static_cast<SDK::APlayerController*>(playerController);
    if (controller == nullptr || world == nullptr || !NativeApi::IsReady()
        || !GameplayAuthorityService::IsCurrentGameThreadWorld(world)
        || !GameplayAuthorityService::IsActorInWorld(controller, world))
    {
        return;
    }

    if (!PlayerRestorationWorldPolicy::CanTrack(_world, world))
    {
        return;
    }
    if (_world == nullptr)
    {
        _world = world;
        _pendingPositionPawns.clear();
        _pendingControllers.clear();
    }

    SDK::AActor* pawn = (*NativeApi::Functions().Mapped.ControllerPawn.In(controller));
    SDK::UNetConnection* connection = AsNetConnection(controller);
    const bool localPlayer = controller->Player != nullptr
        && controller->Player->IsA(SDK::ULocalPlayer::StaticClass());
    const bool restorationPending = connection != nullptr || !localPlayer
        || HasPendingPosition(pawn);
#ifdef _DEBUG
    DebugAdmission* diagnosticAdmission = nullptr;
    bool loginIdentityMatched = false;
    bool identityQualifiedForLog = false;
    std::uint64_t controllerDiagnosticId = 0;
    std::uint64_t admissionDiagnosticId = 0;
    const double joinedAt = DebugClockSeconds();
#endif
    if (restorationPending
        && !HasPendingController(controller))
    {
        PendingController pending{};
        pending.Controller = playerController;
        pending.Pawn = pawn;
#ifdef _DEBUG
        pending.DiagnosticId = NextDebugId();
        pending.JoinedAtSeconds = joinedAt;
        pending.LastObservedPawn = pawn;
        controllerDiagnosticId = pending.DiagnosticId;
#endif
        _pendingControllers.push_back(pending);
    }
    if (connection != nullptr)
    {
        std::vector<std::uint8_t> identity;
        const bool identityQualified = CopyLoginIdentity(connection->PlayerId, identity);
#ifdef _DEBUG
        identityQualifiedForLog = identityQualified;
#endif
        const bool matched = _connectionPolicy.HandoffLogin(
            reinterpret_cast<std::uintptr_t>(world), reinterpret_cast<std::uintptr_t>(connection),
            identityQualified ? identity : std::vector<std::uint8_t>{});
#ifdef _DEBUG
        loginIdentityMatched = matched;
        diagnosticAdmission = FindDebugAdmission(world,
            identityQualified ? identity : std::vector<std::uint8_t>{});
        if (diagnosticAdmission == nullptr)
        {
            DebugAdmission created{};
            created.World = world;
            created.Identity = identityQualified ? identity : std::vector<std::uint8_t>{};
            created.Id = NextDebugId();
            created.ArmedAtSeconds = joinedAt;
            created.PendingAttempt = false;
            _debugAdmissions.push_back(std::move(created));
            diagnosticAdmission = &_debugAdmissions.back();
        }
        diagnosticAdmission->PendingAttempt = false;
        diagnosticAdmission->Connection = connection;
        diagnosticAdmission->Controller = playerController;
        if (diagnosticAdmission->ConnectionId == 0)
        {
            diagnosticAdmission->ConnectionId = NextDebugId();
        }
        if (diagnosticAdmission->ControllerId == 0)
        {
            diagnosticAdmission->ControllerId = controllerDiagnosticId != 0
                ? controllerDiagnosticId : NextDebugId();
        }
        if (pawn != nullptr)
        {
            DebugPawn* diagnosticPawn = FindDebugPawn(pawn, true, -1.0);
            diagnosticAdmission->PawnId = diagnosticPawn != nullptr ? diagnosticPawn->Id : 0;
        }
        admissionDiagnosticId = diagnosticAdmission->Id;
        for (PendingController& pending : _pendingControllers)
        {
            if (pending.Controller == playerController)
            {
                pending.AdmissionId = diagnosticAdmission->Id;
                controllerDiagnosticId = pending.DiagnosticId;
            }
        }
#else
        (void)matched;
#endif
    }
#ifdef _DEBUG
    if (restorationPending)
    {
        for (const PendingController& pending : _pendingControllers)
        {
            if (pending.Controller == playerController)
            {
                controllerDiagnosticId = pending.DiagnosticId;
                if (admissionDiagnosticId == 0)
                {
                    admissionDiagnosticId = pending.AdmissionId;
                }
                break;
            }
        }
        DebugPawn* diagnosticPawn = pawn != nullptr ? FindDebugPawn(pawn, true, -1.0) : nullptr;
        if (diagnosticAdmission != nullptr && diagnosticPawn != nullptr)
        {
            diagnosticAdmission->PawnId = diagnosticPawn->Id;
        }
        const double elapsedAdmission = diagnosticAdmission != nullptr
            && diagnosticAdmission->ArmedAtSeconds >= 0.0
            ? joinedAt - diagnosticAdmission->ArmedAtSeconds : -1.0;
        LOG_INFO("Replay: Player joined during restoration tracking: eventTime = %.3f, elapsedAdmission = %.3f, admissionId = %llu, connectionId = %llu, controllerId = %llu, pawnId = %llu, world = %p, controller = %p, pawn = %p, rosterSize = %d, networkConnection = %s, localPlayer = %s, identityQualified = %s, handoff = %s, pendingAdmissions = %zu, pendingControllers = %zu, pendingPawns = %zu",
            joinedAt, elapsedAdmission,
            static_cast<unsigned long long>(admissionDiagnosticId),
            static_cast<unsigned long long>(diagnosticAdmission != nullptr
                ? diagnosticAdmission->ConnectionId : 0),
            static_cast<unsigned long long>(controllerDiagnosticId),
            static_cast<unsigned long long>(diagnosticPawn != nullptr ? diagnosticPawn->Id : 0),
            world, playerController, pawn,
            NativeApi::Functions().GetWorldNumPlayerControllers(world),
            connection != nullptr ? "yes" : "no", localPlayer ? "yes" : "no",
            connection != nullptr && identityQualifiedForLog ? "yes"
                : connection != nullptr ? "no" : "n/a",
            loginIdentityMatched ? "matched" : connection != nullptr ? "unmatched" : "not network",
            _connectionPolicy.PendingAttemptCount(reinterpret_cast<std::uintptr_t>(world)),
            _pendingControllers.size(), _pendingPositionPawns.size());
    }
#endif
}

/** Retires pending controller and pawn barriers before native connection cleanup. */
void PlayerRestorationService::OnPlayerLeft(void* playerController)
{
    auto* controller = static_cast<SDK::APlayerController*>(playerController);
    if (controller == nullptr || _world == nullptr || !NativeApi::IsReady())
    {
        return;
    }

    SDK::AActor* pawn = GameplayAuthorityService::IsActorInWorld(controller, _world)
        ? (*NativeApi::Functions().Mapped.ControllerPawn.In(controller)) : nullptr;
#ifdef _DEBUG
    std::uint64_t controllerDiagnosticId = 0;
    std::uint64_t admissionDiagnosticId = 0;
    for (const PendingController& pending : _pendingControllers)
    {
        if (pending.Controller == playerController)
        {
            controllerDiagnosticId = pending.DiagnosticId;
            admissionDiagnosticId = pending.AdmissionId;
            break;
        }
    }
#endif
    for (auto current = _pendingControllers.begin(); current != _pendingControllers.end();)
    {
        if (current->Controller == playerController)
        {
            _pendingPositionPawns.erase(std::remove_if(_pendingPositionPawns.begin(), _pendingPositionPawns.end(),
                [current](const PendingPosition& entry) { return entry.Pawn == current->Pawn; }),
                _pendingPositionPawns.end());
            current = _pendingControllers.erase(current);
        }
        else
        {
            ++current;
        }
    }
    _pendingPositionPawns.erase(std::remove_if(_pendingPositionPawns.begin(), _pendingPositionPawns.end(),
        [pawn](const PendingPosition& entry) { return entry.Pawn == pawn; }), _pendingPositionPawns.end());
#ifdef _DEBUG
    _debugPawns.erase(std::remove_if(_debugPawns.begin(), _debugPawns.end(),
        [pawn](const DebugPawn& record) { return record.Pawn == pawn; }), _debugPawns.end());
    for (DebugAdmission& record : _debugAdmissions)
    {
        if (record.Controller == playerController)
        {
            record.ControllerDeparted = true;
        }
    }
    _debugAdmissions.erase(std::remove_if(_debugAdmissions.begin(), _debugAdmissions.end(),
        [playerController](const DebugAdmission& record)
        {
            return record.Controller == playerController && record.CleanupObserved;
        }), _debugAdmissions.end());
    LOG_INFO("Replay: Player left during restoration tracking: admissionId = %llu, controllerId = %llu, world = %p, controller = %p, pawn = %p, pendingAdmissions = %zu, pendingControllers = %zu, pendingPawns = %zu",
        static_cast<unsigned long long>(admissionDiagnosticId),
        static_cast<unsigned long long>(controllerDiagnosticId), _world,
        playerController, pawn,
        _connectionPolicy.PendingAttemptCount(reinterpret_cast<std::uintptr_t>(_world)),
        _pendingControllers.size(), _pendingPositionPawns.size());
#endif
}

/** Retires pawn evidence at the native world-end boundary. */
void PlayerRestorationService::OnWorldEnding(SDK::UWorld* world)
{
#ifdef _DEBUG
    if (world == nullptr || world == _world)
    {
        LOG_INFO("Replay: Restoration observations retired with world: world = %p, diagnosticRecords = %zu, pendingAdmissions = %zu, pendingControllers = %zu, pendingPawns = %zu",
            world,
            static_cast<std::size_t>(std::count_if(_debugAdmissions.begin(), _debugAdmissions.end(),
                [world](const DebugAdmission& record) { return world == nullptr || record.World == world; })),
            _connectionPolicy.PendingAttemptCount(reinterpret_cast<std::uintptr_t>(world)),
            _pendingControllers.size(), _pendingPositionPawns.size());
    }
#endif
    if (world != nullptr)
    {
        _connectionPolicy.RetireWorld(reinterpret_cast<std::uintptr_t>(world));
    }
    if (world == nullptr || world == _world)
    {
        const std::uint64_t retiredWorld = reinterpret_cast<std::uintptr_t>(_world);
        _connectionPolicy.RetireWorld(retiredWorld);
        _world = nullptr;
        _pendingPositionPawns.clear();
        _pendingControllers.clear();
#ifdef _DEBUG
        _debugAdmissions.erase(std::remove_if(_debugAdmissions.begin(), _debugAdmissions.end(),
            [world](const DebugAdmission& record) { return world == nullptr || record.World == world; }),
            _debugAdmissions.end());
        _debugPawns.clear();
#endif
    }
}

/** Confirms a pawn is in-world and has no saved-character operation awaiting qualification. */
bool PlayerRestorationService::IsRestored(const SDK::AActor* pawn)
{
    return pawn != nullptr && _world != nullptr && NativeApi::IsReady()
        && GameplayAuthorityService::IsCurrentGameThreadWorld(_world)
        && GameplayAuthorityService::IsActorInWorld(pawn, _world)
        && !NeedsFacilityProtection(pawn);
}

/** Checks the controller and pawn restoration barrier for reconnect recovery. */
bool PlayerRestorationService::IsRestoredForController(SDK::APlayerController* controller,
    const SDK::AActor* pawn)
{
    if (controller == nullptr || !NativeApi::IsReady()
        || !GameplayAuthorityService::IsActorInWorld(controller, _world)
        || (*NativeApi::Functions().Mapped.ControllerPawn.In(controller)) != pawn
        || HasPendingController(controller)
        || !IsRestored(pawn))
    {
        return false;
    }

    return true;
}

/** Returns only the saved-inside arrival for the current controller's pawn. */
bool PlayerRestorationService::HasArrivedAtSavedFacilityDestination(
    SDK::APlayerController* controller, const SDK::AActor* pawn)
{
    if (controller == nullptr || pawn == nullptr || _world == nullptr || !NativeApi::IsReady()
        || !GameplayAuthorityService::IsCurrentGameThreadWorld(_world)
        || !GameplayAuthorityService::IsActorInWorld(controller, _world)
        || !GameplayAuthorityService::IsActorInWorld(pawn, _world)
        || (*NativeApi::Functions().Mapped.ControllerPawn.In(controller)) != pawn)
    {
        return false;
    }
    const auto position = std::find_if(_pendingPositionPawns.begin(), _pendingPositionPawns.end(),
        [pawn](const PendingPosition& entry) { return entry.Pawn == pawn; });
    return position != _pendingPositionPawns.end()
        && IsSavedFacilityArrival(position->Destination, position->Arrived);
}

/** Protects unresolved logins and saved FE1 destinations until live membership takes over. */
bool PlayerRestorationService::HasPendingRestoration(const SDK::UWorld* world)
{
    if (world == nullptr)
    {
        return false;
    }
    if (_connectionPolicy.HasPending(reinterpret_cast<std::uintptr_t>(world)))
    {
        return true;
    }
    if (_world != world)
    {
        return false;
    }
    for (const PendingController& pending : _pendingControllers)
    {
        auto* controller = static_cast<SDK::APlayerController*>(pending.Controller);
        if (controller == nullptr || !GameplayAuthorityService::IsActorInWorld(controller, _world))
        {
            return true;
        }
        SDK::AActor* pawn = (*NativeApi::Functions().Mapped.ControllerPawn.In(controller));
        if (NeedsFacilityProtection(pawn))
        {
            return true;
        }
    }
    return std::any_of(_pendingPositionPawns.begin(), _pendingPositionPawns.end(),
        [](const PendingPosition& entry) { return NeedsFacilityProtection(entry); });
}

/** Arms restoration protection before the native saved-character operation begins. */
void __fastcall PlayerRestorationService::LoadPlayerCharacterDataDetour(
    SDK::ACrCharacterPlayerBase* character, bool& firstFlag, bool& secondFlag)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::LoadPlayerCharacterDataDetour);
    RecordUnresolvedRestoreOperation(character);
    {
        CharacterLoadScope scope(HasPendingPosition(character) ? character : nullptr);
        REPLAY_PERF_FORWARD(replayPerformanceScope,
            _original(character, firstFlag, secondFlag));
    }
#ifdef _DEBUG
    DebugPawn* diagnosticPawn = FindDebugPawn(character, false, -1.0);
    const double now = DebugClockSeconds();
    LOG_INFO("Replay: Native character load returned: pawnId = %llu, loadElapsed = %.3f, facilityProtection = %s, firstFlag = %s, secondFlag = %s, pendingAdmissions = %zu, pendingControllers = %zu, pendingPawns = %zu",
        static_cast<unsigned long long>(diagnosticPawn != nullptr ? diagnosticPawn->Id : 0),
        diagnosticPawn != nullptr && diagnosticPawn->LoadStartedAtSeconds >= 0.0 && now >= 0.0
            ? now - diagnosticPawn->LoadStartedAtSeconds : -1.0,
        NeedsFacilityProtection(character) ? "retained" : "none",
        firstFlag ? "true" : "false", secondFlag ? "true" : "false",
        _connectionPolicy.PendingAttemptCount(reinterpret_cast<std::uintptr_t>(_world)),
        _pendingControllers.size(), _pendingPositionPawns.size());
#endif
}

/** Observes the native output before its caller consumes or destroys its containers. */
bool __fastcall PlayerRestorationService::GetCharacterPlayerSaveDataDetour(
    SDK::ACrGameStateBase* gameState, SDK::ACrCharacterPlayerBase* character,
    SDK::FCrCharacterPlayerBaseSaveDataPerPlayer& data)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::GetCharacterPlayerSaveDataDetour);
    bool found = false;
    REPLAY_PERF_FORWARD(replayPerformanceScope,
        found = _originalSavedData(gameState, character, data));
    if (character != nullptr && character == LoadingCharacter)
    {
        const auto entry = std::find_if(_pendingPositionPawns.begin(), _pendingPositionPawns.end(),
            [character](const PendingPosition& item) { return item.Pawn == character; });
        if (entry != _pendingPositionPawns.end())
        {
            // A failed native lookup has no saved transform to apply.
            if (found)
            {
                const auto* transform = static_cast<const SDK::FTransform*>(
                    NativeApi::Functions().Mapped.PlayerSavedWorldTransform.In(&data));
                const SDK::FVector& position = transform->Translation;
                entry->Destination = ClassifySavedFacilityDestination(position.X, position.Y, position.Z);
                entry->SavedPositionKnown = std::isfinite(position.X)
                    && std::isfinite(position.Y) && std::isfinite(position.Z);
                entry->SavedPositionX = position.X;
                entry->SavedPositionY = position.Y;
                entry->SavedPositionZ = position.Z;
                entry->Arrived = false;
            }
            else
            {
                entry->Destination = SavedFacilityDestination::Outside;
                entry->SavedPositionKnown = false;
                entry->Arrived = true;
            }
#ifdef _DEBUG
            DebugPawn* diagnostic = FindDebugPawn(character, true, -1.0);
            if (diagnostic != nullptr)
            {
                diagnostic->SavedLookupCompleted = true;
                diagnostic->SavedPositionKnown = false;
                if (found)
                {
                    const auto* transform = static_cast<const SDK::FTransform*>(
                        NativeApi::Functions().Mapped.PlayerSavedWorldTransform.In(&data));
                    const SDK::FVector& position = transform->Translation;
                    diagnostic->SavedPositionKnown = std::isfinite(position.X)
                        && std::isfinite(position.Y) && std::isfinite(position.Z);
                    diagnostic->SavedPositionX = position.X;
                    diagnostic->SavedPositionY = position.Y;
                    diagnostic->SavedPositionZ = position.Z;
                }
            }
            LOG_INFO("Replay: Saved character destination classified: destination = %s, pawn = %p",
                entry->Destination == SavedFacilityDestination::Inside ? "inside"
                : entry->Destination == SavedFacilityDestination::Outside ? (found ? "outside" : "no save") : "unknown",
                character);
#endif
        }
    }
    return found;
}

/** Arms login protection before the native asynchronous admission callback can yield. */
void __fastcall PlayerRestorationService::PreLoginAsyncDetour(SDK::ACrGameModeBase* gameMode,
    const UC::FString& address, const UC::FString& options,
    const SDK::FUniqueNetIdRepl& playerId,
    const SDK::TDelegate<void(const UC::FString&)>& completion)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::PreLoginAsyncDetour);
    SDK::UWorld* world = gameMode != nullptr
        ? GameplayAuthorityService::ActorOwningWorld(gameMode) : nullptr;
    std::vector<std::uint8_t> identity;
    const bool identityQualified = CopyLoginIdentity(playerId, identity);
    bool loginArmed = false;
#ifdef _DEBUG
    DebugAdmission* diagnosticAdmission = nullptr;
    double armedAtSeconds = -1.0;
#endif
    if (world != nullptr && GameplayAuthorityService::AllowsGameplayMutation(world))
    {
        if (_world == nullptr && PlayerRestorationWorldPolicy::CanTrack(_world, world))
        {
            _world = world;
            _pendingPositionPawns.clear();
            _pendingControllers.clear();
        }
        loginArmed = _connectionPolicy.ArmLogin(reinterpret_cast<std::uintptr_t>(world),
            identityQualified ? identity : std::vector<std::uint8_t>{});
#ifdef _DEBUG
        if (loginArmed)
        {
            DebugAdmission record{};
            record.World = world;
            record.Identity = identityQualified ? identity : std::vector<std::uint8_t>{};
            record.Id = NextDebugId();
            record.ArmedAtSeconds = DebugClockSeconds();
            armedAtSeconds = record.ArmedAtSeconds;
            _debugAdmissions.push_back(std::move(record));
            diagnosticAdmission = &_debugAdmissions.back();
        }
#endif
    }
#ifdef _DEBUG
    LOG_INFO("Replay: Player restoration admission armed: loginId = %llu, eventTime = %.3f, armed = %s, identityQualified = %s, pendingAdmissions = %zu, pendingControllers = %zu, pendingPawns = %zu",
        static_cast<unsigned long long>(diagnosticAdmission != nullptr ? diagnosticAdmission->Id : 0),
        armedAtSeconds, loginArmed ? "yes" : "no", identityQualified ? "yes" : "no",
        _connectionPolicy.PendingAttemptCount(reinterpret_cast<std::uintptr_t>(world)),
        _pendingControllers.size(), _pendingPositionPawns.size());
#endif
    REPLAY_PERF_FORWARD(replayPerformanceScope,
        _originalPreLoginAsync(gameMode, address, options, playerId, completion));
}

/** Retires the exact pending login identity before native connection state is destroyed. */
void __fastcall PlayerRestorationService::NetConnectionCleanUpDetour(
    SDK::UNetConnection* connection)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::NetConnectionCleanUpDetour);
    const bool gameThread = _self != nullptr && _self->hooks != nullptr
        && _self->hooks->Engine != nullptr && _self->hooks->Engine->IsGameThread != nullptr
        && _self->hooks->Engine->IsGameThread();
    SDK::UWorld* world = gameThread && connection != nullptr && connection->Driver != nullptr
        ? connection->Driver->World : nullptr;
    if (connection != nullptr && connection->Driver != nullptr && connection->Driver->World != nullptr
        && gameThread)
    {
        std::vector<std::uint8_t> identity;
        const bool identityQualified = CopyLoginIdentity(connection->PlayerId, identity);
        const ConnectionAdmissionPolicy::CleanupMatch cleanupMatch = _connectionPolicy.RetireConnection(
            reinterpret_cast<std::uintptr_t>(connection->Driver->World),
            reinterpret_cast<std::uintptr_t>(connection),
            identityQualified ? identity : std::vector<std::uint8_t>{});
#ifdef _DEBUG
        DebugAdmission* diagnosticAdmission = nullptr;
        if (cleanupMatch == ConnectionAdmissionPolicy::CleanupMatch::AcceptedConnection)
        {
            const auto found = std::find_if(_debugAdmissions.begin(), _debugAdmissions.end(),
                [connection](const DebugAdmission& record) { return record.Connection == connection; });
            if (found != _debugAdmissions.end())
            {
                diagnosticAdmission = &*found;
            }
        }
        else if (identityQualified)
        {
            diagnosticAdmission = FindDebugAdmission(connection->Driver->World,
                identity);
        }
        else if (cleanupMatch == ConnectionAdmissionPolicy::CleanupMatch::None)
        {
            diagnosticAdmission = FindDebugAdmission(connection->Driver->World, {});
        }
        const std::uint64_t diagnosticId = diagnosticAdmission != nullptr
            ? diagnosticAdmission->Id : NextDebugId();
        const std::uint64_t connectionDiagnosticId = diagnosticAdmission != nullptr
            ? diagnosticAdmission->ConnectionId : NextDebugId();
        if (diagnosticAdmission != nullptr
            && cleanupMatch != ConnectionAdmissionPolicy::CleanupMatch::None)
        {
            const std::uint64_t retiredDiagnosticId = diagnosticAdmission->Id;
            diagnosticAdmission->CleanupObserved = true;
            diagnosticAdmission->PendingAttempt = false;
            if (diagnosticAdmission->ControllerDeparted || diagnosticAdmission->Controller == nullptr)
            {
                _debugAdmissions.erase(std::remove_if(_debugAdmissions.begin(), _debugAdmissions.end(),
                    [retiredDiagnosticId](const DebugAdmission& record)
                    { return record.Id == retiredDiagnosticId; }), _debugAdmissions.end());
            }
        }
        const char* matchName = cleanupMatch == ConnectionAdmissionPolicy::CleanupMatch::AcceptedConnection
            ? "accepted connection" : cleanupMatch == ConnectionAdmissionPolicy::CleanupMatch::PendingAttempt
                ? "pending attempt" : "none";
        LOG_INFO("Replay: Player connection cleanup observed: loginId = %llu, connectionId = %llu, match = %s, identityQualified = %s, gameThread = yes, pendingAdmissions = %zu, pendingControllers = %zu, pendingPawns = %zu",
            static_cast<unsigned long long>(diagnosticId),
            static_cast<unsigned long long>(connectionDiagnosticId), matchName,
            identityQualified ? "yes" : "no",
            _connectionPolicy.PendingAttemptCount(reinterpret_cast<std::uintptr_t>(connection->Driver->World)),
            _pendingControllers.size(), _pendingPositionPawns.size());
#endif
    }
#ifdef _DEBUG
    else
    {
        LOG_INFO("Replay: Player connection cleanup could not match an admission: connectionId = %llu, gameThread = %s, world = %s, pendingCounts = unavailable",
            static_cast<unsigned long long>(NextDebugId()),
            gameThread ? "yes" : "no", world != nullptr ? "available" : "unavailable");
    }
#endif
    REPLAY_PERF_FORWARD(replayPerformanceScope, _originalNetConnectionCleanUp(connection));
}

/** Copies the native replicated player-ID bytes for exact login-to-connection correlation. */
bool PlayerRestorationService::CopyLoginIdentity(const SDK::FUniqueNetIdRepl& playerId,
    std::vector<std::uint8_t>& identity)
{
    const auto& bytes = playerId.ReplicationBytes;
    if (!bytes.IsValid() || bytes.Num() <= 0)
    {
        return false;
    }
    identity.clear();
    identity.reserve(static_cast<std::size_t>(bytes.Num()));
    for (std::int32_t index = 0; index < bytes.Num(); ++index)
    {
        identity.push_back(bytes[index]);
    }
    return true;
}

/** Checks whether one actor has an unresolved saved-character load operation. */
bool PlayerRestorationService::HasPendingPosition(const SDK::AActor* pawn)
{
    return pawn != nullptr && std::any_of(_pendingPositionPawns.begin(), _pendingPositionPawns.end(),
        [pawn](const PendingPosition& entry) { return entry.Pawn == pawn; });
}

/** Returns whether the saved destination still needs facility protection. */
bool PlayerRestorationService::NeedsFacilityProtection(const SDK::AActor* pawn)
{
    const auto entry = std::find_if(_pendingPositionPawns.begin(), _pendingPositionPawns.end(),
        [pawn](const PendingPosition& item) { return item.Pawn == pawn; });
    return entry == _pendingPositionPawns.end() || NeedsFacilityProtection(*entry);
}

/** Includes native transform arrival for saved destinations outside the facility. */
bool PlayerRestorationService::NeedsFacilityProtection(const PendingPosition& position)
{
    return NeedsFacilityRestorationProtection(position.Destination, position.Arrived)
        || NeedsSavedPositionArrival(position.Destination, position.SavedPositionKnown,
            position.Arrived);
}

/** Lets authoritative live membership take over once the saved-inside pawn arrives. */
void PlayerRestorationService::ObserveFacilityDestinations(SDK::UWorld* world)
{
    if (world == nullptr || world != _world || !GameplayAuthorityService::IsCurrentGameThreadWorld(world))
    {
        return;
    }
    for (PendingPosition& entry : _pendingPositionPawns)
    {
        if (entry.Arrived || entry.Pawn == nullptr
            || !GameplayAuthorityService::IsActorInWorld(entry.Pawn, world))
        {
            continue;
        }
        if (entry.Destination == SavedFacilityDestination::Inside)
        {
            bool inside = false;
            if (FE1Facility::TryReadPlayerMembership(entry.Pawn, inside) && inside
                && FE1Facility::ContainsActor(entry.Pawn))
            {
                entry.Arrived = true;
#ifdef _DEBUG
                LOG_INFO("Replay: Player arrived at the saved facility destination: pawn = %p", entry.Pawn);
#endif
            }
        }
        else if (NeedsSavedPositionArrival(entry.Destination, entry.SavedPositionKnown,
            entry.Arrived))
        {
            SDK::USceneComponent* root = (*NativeApi::Functions().Mapped.ActorRootComponent.In(
                entry.Pawn));
            if (root == nullptr)
            {
                continue;
            }
            const SDK::FVector position = root->K2_GetComponentLocation();
            const double positionError = (std::max)(
                (std::max)(std::abs(position.X - entry.SavedPositionX),
                    std::abs(position.Y - entry.SavedPositionY)),
                std::abs(position.Z - entry.SavedPositionZ));
            if (std::isfinite(position.X) && std::isfinite(position.Y)
                && std::isfinite(position.Z) && positionError <= 2.0)
            {
                entry.Arrived = true;
#ifdef _DEBUG
                LOG_INFO("Replay: Player arrived at the saved outside position: pawn = %p, positionError = %.3f",
                    entry.Pawn, positionError);
#endif
            }
        }
    }
}

/** Records a load operation without treating its return as position readiness. */
void PlayerRestorationService::RecordUnresolvedRestoreOperation(
    SDK::ACrCharacterPlayerBase* character)
{
    if (character == nullptr || _self == nullptr || _self->hooks == nullptr
        || _self->hooks->Engine == nullptr || _self->hooks->Engine->IsGameThread == nullptr
        || !_self->hooks->Engine->IsGameThread())
    {
        return;
    }

    SDK::UWorld* world = GameplayAuthorityService::ActorOwningWorld(character);
    if (world == nullptr || !GameplayAuthorityService::AllowsGameplayMutation(world)
        || !GameplayAuthorityService::IsCurrentGameThreadWorld(world))
    {
        return;
    }
    if (!PlayerRestorationWorldPolicy::CanTrack(_world, world))
    {
        return;
    }
    if (_world == nullptr)
    {
        _world = world;
        _pendingPositionPawns.clear();
        _pendingControllers.clear();
    }

    const auto destination = std::find_if(_pendingPositionPawns.begin(), _pendingPositionPawns.end(),
        [character](const PendingPosition& entry) { return entry.Pawn == character; });
    if (destination == _pendingPositionPawns.end())
    {
        _pendingPositionPawns.push_back({ character, SavedFacilityDestination::Unknown, false });
    }
    else
    {
        destination->Destination = SavedFacilityDestination::Unknown;
        destination->Arrived = false;
    }
    for (PendingController& pending : _pendingControllers)
    {
        auto* controller = static_cast<SDK::APlayerController*>(pending.Controller);
        if (GameplayAuthorityService::IsActorInWorld(controller, world)
            && (*NativeApi::Functions().Mapped.ControllerPawn.In(controller)) == character)
        {
            pending.Pawn = character;
        }
    }
#ifdef _DEBUG
    DebugPawn* diagnosticPawn = FindDebugPawn(character, true, DebugClockSeconds());
    LOG_INFO("Replay: Native character load began: pawnId = %llu, world = %p, pawn = %p, loadTime = %.3f, result = unresolved, pendingAdmissions = %zu, pendingControllers = %zu, pendingPawns = %zu",
        static_cast<unsigned long long>(diagnosticPawn != nullptr ? diagnosticPawn->Id : 0),
        world, character,
        diagnosticPawn != nullptr ? diagnosticPawn->LoadStartedAtSeconds : -1.0,
        _connectionPolicy.PendingAttemptCount(reinterpret_cast<std::uintptr_t>(world)),
        _pendingControllers.size(), _pendingPositionPawns.size());
#endif
}

/** Reports whether this controller still holds its PostLogin restoration barrier. */
bool PlayerRestorationService::HasPendingController(const SDK::APlayerController* controller)
{
    return controller != nullptr && std::find_if(_pendingControllers.begin(),
        _pendingControllers.end(), [controller](const PendingController& pending)
        {
            return pending.Controller == controller;
        }) != _pendingControllers.end();
}

/** Validates UPlayer's runtime class before exposing connection-only fields. */
SDK::UNetConnection* PlayerRestorationService::AsNetConnection(SDK::APlayerController* controller)
{
    return controller != nullptr && controller->Player != nullptr
        && controller->Player->IsA(SDK::UNetConnection::StaticClass())
        ? static_cast<SDK::UNetConnection*>(controller->Player) : nullptr;
}

#ifdef _DEBUG
/** Reads the authoritative world's gameplay clock only when its native binding is ready. */
double PlayerRestorationService::DebugClockSeconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/** Allocates process-local diagnostic ids without exposing native account identities. */
std::uint64_t PlayerRestorationService::NextDebugId()
{
    return _nextDebugId.fetch_add(1);
}

/** Finds a pawn's diagnostic record and creates it only for a currently observed pawn. */
PlayerRestorationService::DebugPawn* PlayerRestorationService::FindDebugPawn(
    SDK::AActor* pawn, bool create, double loadStartedAt)
{
    if (pawn == nullptr)
    {
        return nullptr;
    }
    const auto found = std::find_if(_debugPawns.begin(), _debugPawns.end(),
        [pawn](const DebugPawn& record) { return record.Pawn == pawn; });
    if (found != _debugPawns.end())
    {
        if (loadStartedAt >= 0.0)
        {
            found->LoadStartedAtSeconds = loadStartedAt;
            found->LastSampleSeconds = -1.0;
            found->SavedLookupCompleted = false;
            found->SavedPositionKnown = false;
            found->StateObserved = false;
        }
        return &*found;
    }
    if (!create)
    {
        return nullptr;
    }
    DebugPawn record{};
    record.Pawn = pawn;
    record.Id = NextDebugId();
    record.LoadStartedAtSeconds = loadStartedAt;
    _debugPawns.push_back(record);
    return &_debugPawns.back();
}

/** Retires a resolved pawn snapshot without changing native restoration barriers. */
void PlayerRestorationService::RetireDebugPawn(const SDK::AActor* pawn)
{
    _debugPawns.erase(std::remove_if(_debugPawns.begin(), _debugPawns.end(),
        [pawn](const DebugPawn& record) { return record.Pawn == pawn; }),
        _debugPawns.end());
}

/** Formats saved coordinates captured by the native lookup, including missing records. */
void PlayerRestorationService::FormatDebugSavedPosition(const DebugPawn& record,
    char* output, std::size_t capacity)
{
    if (record.SavedPositionKnown)
    {
        std::snprintf(output, capacity, "(%.3f,%.3f,%.3f)",
            record.SavedPositionX, record.SavedPositionY, record.SavedPositionZ);
    }
    else
    {
        std::snprintf(output, capacity, "%s", record.SavedLookupCompleted ? "unavailable" : "lookup pending");
    }
}

/** Finds the oldest matching unhanded record while keeping overlapping attempts distinct. */
PlayerRestorationService::DebugAdmission* PlayerRestorationService::FindDebugAdmission(
    SDK::UWorld* world, const std::vector<std::uint8_t>& identity)
{
    const auto found = std::find_if(_debugAdmissions.begin(), _debugAdmissions.end(),
        [world, &identity](const DebugAdmission& record)
        {
            return record.World == world && record.PendingAttempt
                && record.Identity == identity;
        });
    return found == _debugAdmissions.end() ? nullptr : &*found;
}

/** Samples only pending records, emitting state transitions and five-second position samples. */
void PlayerRestorationService::ObservePendingDebug(SDK::UWorld* world)
{
    if (world == nullptr || world != _world || !NativeApi::IsReady()
        || !GameplayAuthorityService::AllowsGameplayMutation(world)
        || !GameplayAuthorityService::IsCurrentGameThreadWorld(world))
    {
        return;
    }

    const double now = DebugClockSeconds();
    constexpr double SamplePeriodSeconds = 5.0;
    for (DebugAdmission& admission : _debugAdmissions)
    {
        if (admission.World != world || !admission.PendingAttempt)
        {
            continue;
        }
        const double age = now >= 0.0 && admission.ArmedAtSeconds >= 0.0
            ? now - admission.ArmedAtSeconds : -1.0;
        if (admission.LastSampleSeconds < 0.0 || now < 0.0
            || now - admission.LastSampleSeconds >= SamplePeriodSeconds)
        {
            admission.LastSampleSeconds = now;
            LOG_INFO("Replay: Player restoration admission remains pending: loginId = %llu, age = %.3f, identityQualified = %s, connection = %s, controller = %s, pendingAdmissions = %zu, pendingControllers = %zu, pendingPawns = %zu",
                static_cast<unsigned long long>(admission.Id), age,
                admission.Identity.empty() ? "no" : "yes",
                admission.Connection != nullptr ? "associated" : "unassociated",
                admission.Controller != nullptr ? "joined" : "not joined",
                _connectionPolicy.PendingAttemptCount(reinterpret_cast<std::uintptr_t>(world)),
                _pendingControllers.size(), _pendingPositionPawns.size());
        }
    }

    for (PendingController& pending : _pendingControllers)
    {
        auto* controller = static_cast<SDK::APlayerController*>(pending.Controller);
        if (controller == nullptr || !GameplayAuthorityService::IsActorInWorld(controller, world))
        {
            continue;
        }
        SDK::AActor* pawn = (*NativeApi::Functions().Mapped.ControllerPawn.In(controller));
        const bool possessionAvailable = pawn != nullptr;
        if (pawn != pending.LastObservedPawn)
        {
            DebugPawn* observedPawn = pawn != nullptr ? FindDebugPawn(pawn, false, -1.0) : nullptr;
            pending.LastObservedPawn = pawn;
            pending.LastSampleSeconds = now;
            LOG_INFO("Replay: Player possession changed during restoration observation: admissionId = %llu, controllerId = %llu, pawnId = %llu, possession = %s, world = %p, controller = %p, pawn = %p, elapsedLogin = %.3f, pendingAdmissions = %zu, pendingControllers = %zu, pendingPawns = %zu",
                static_cast<unsigned long long>(pending.AdmissionId),
                static_cast<unsigned long long>(pending.DiagnosticId),
                static_cast<unsigned long long>(observedPawn != nullptr ? observedPawn->Id : 0),
                possessionAvailable ? "available" : "unavailable", world, controller, pawn,
                now >= 0.0 && pending.JoinedAtSeconds >= 0.0 ? now - pending.JoinedAtSeconds : -1.0,
                _connectionPolicy.PendingAttemptCount(reinterpret_cast<std::uintptr_t>(world)),
                _pendingControllers.size(), _pendingPositionPawns.size());
        }
        if (pawn == nullptr || !GameplayAuthorityService::IsActorInWorld(pawn, world))
        {
            continue;
        }

        DebugPawn* record = FindDebugPawn(pawn, false, -1.0);
        if (record == nullptr)
        {
            continue;
        }
        const double ageStart = record->LoadStartedAtSeconds >= 0.0
            ? record->LoadStartedAtSeconds : pending.JoinedAtSeconds;
        const double observationAge = now >= 0.0 && ageStart >= 0.0 ? now - ageStart : -1.0;

        SDK::USceneComponent* root = (*NativeApi::Functions().Mapped.ActorRootComponent.In(pawn));
        const bool rootAvailable = root != nullptr;
        SDK::FVector position{};
        bool positionAvailable = false;
        if (rootAvailable)
        {
            position = root->K2_GetComponentLocation();
            positionAvailable = std::isfinite(position.X) && std::isfinite(position.Y)
                && std::isfinite(position.Z);
        }

        bool forgottenInside = false;
        const bool forgottenAvailable = FE1Facility::TryReadPlayerMembership(pawn, forgottenInside);
        const bool facilityAvailable = positionAvailable;
        const bool facilityInside = facilityAvailable && FE1Facility::ContainsActor(pawn);
        const bool trappedAvailable = positionAvailable;
        const auto recoveryDefinitions = FE1PlayerRecoveryCatalog::Definitions();
        const bool trappedInside = trappedAvailable
            && std::find_if(recoveryDefinitions.begin(), recoveryDefinitions.end(),
                [&position](const PlayerRecoveryDefinition& definition)
                {
                    return PlayerRecoveryPolicy::Contains(definition,
                        position.X, position.Y, position.Z);
                }) != recoveryDefinitions.end();
        const bool protectionPending = NeedsFacilityProtection(pawn);
        const bool stateChanged = !record->StateObserved || record->LastRoot != root
            || record->LastProtectionPending != protectionPending
            || record->LastRootAvailable != rootAvailable
            || record->LastForgottenAvailable != forgottenAvailable
            || (forgottenAvailable && record->LastForgottenInside != forgottenInside)
            || record->LastFacilityAvailable != facilityAvailable
            || (facilityAvailable && record->LastFacilityInside != facilityInside)
            || record->LastTrappedAvailable != trappedAvailable
            || (trappedAvailable && record->LastTrappedInside != trappedInside);
        const bool periodicSample = protectionPending && (record->LastSampleSeconds < 0.0 || now < 0.0
            || now - record->LastSampleSeconds >= SamplePeriodSeconds);
        if (stateChanged || periodicSample)
        {
            const char* description = stateChanged
                ? "Player restoration state changed"
                : "Player restoration remains unresolved";
            char positionX[32] = "n/a";
            char positionY[32] = "n/a";
            char positionZ[32] = "n/a";
            if (positionAvailable)
            {
                std::snprintf(positionX, sizeof(positionX), "%.3f", position.X);
                std::snprintf(positionY, sizeof(positionY), "%.3f", position.Y);
                std::snprintf(positionZ, sizeof(positionZ), "%.3f", position.Z);
            }
            const auto admission = std::find_if(_debugAdmissions.begin(), _debugAdmissions.end(),
                [&pending](const DebugAdmission& item) { return item.Id == pending.AdmissionId; });
            const double admissionStart = admission != _debugAdmissions.end()
                ? admission->ArmedAtSeconds : pending.JoinedAtSeconds;
            char savedPosition[128]{};
            FormatDebugSavedPosition(*record, savedPosition, sizeof(savedPosition));
            LOG_INFO("Replay: %s: admissionId = %llu, controllerId = %llu, pawnId = %llu, elapsedLogin = %.3f, elapsedLoad = %.3f, world = %p, controller = %p, pawn = %p, possession = %s, root = %s, position = %s, worldPosition = (%s, %s, %s), forgottenEngine = %s, facility = %s, trappedRegion = %s, savedPosition = %s, movementState = unavailable, streamingFloor = unavailable, completionBoundary = unavailable, facilityProtection = %s",
                description, static_cast<unsigned long long>(pending.AdmissionId),
                static_cast<unsigned long long>(pending.DiagnosticId),
                static_cast<unsigned long long>(record->Id),
                now >= 0.0 && admissionStart >= 0.0 ? now - admissionStart : -1.0,
                now >= 0.0 && record->LoadStartedAtSeconds >= 0.0
                    ? now - record->LoadStartedAtSeconds : -1.0,
                world, controller, pawn, possessionAvailable ? "available" : "unavailable",
                rootAvailable ? "available" : "unavailable",
                positionAvailable ? "available" : "unavailable",
                positionX, positionY, positionZ,
                forgottenAvailable ? (forgottenInside ? "inside" : "outside") : "unavailable",
                facilityAvailable ? (facilityInside ? "inside" : "outside") : "unavailable",
                trappedAvailable ? (trappedInside ? "inside" : "outside") : "unavailable",
                savedPosition, protectionPending ? "retained" : "none");
            if (periodicSample)
            {
                record->LastSampleSeconds = now;
            }
        }
        record->LastProtectionPending = protectionPending;
        record->LastRoot = root;
        record->LastRootAvailable = rootAvailable;
        record->LastForgottenAvailable = forgottenAvailable;
        record->LastForgottenInside = forgottenInside;
        record->LastFacilityAvailable = facilityAvailable;
        record->LastFacilityInside = facilityInside;
        record->LastTrappedAvailable = trappedAvailable;
        record->LastTrappedInside = trappedInside;
        record->StateObserved = true;
        if (!protectionPending)
        {
            RetireDebugPawn(pawn);
        }
    }

    for (const PendingPosition& position : _pendingPositionPawns)
    {
        SDK::AActor* pawn = position.Pawn;
        const bool hasControllerObserver = std::any_of(_pendingControllers.begin(),
            _pendingControllers.end(), [pawn](const PendingController& pending)
            { return pending.Pawn == pawn || pending.LastObservedPawn == pawn; });
        if (!hasControllerObserver && pawn != nullptr
            && GameplayAuthorityService::IsActorInWorld(pawn, world))
        {
            DebugPawn* record = FindDebugPawn(pawn, false, -1.0);
            if (record == nullptr)
            {
                continue;
            }
            const double observationAge = now >= 0.0 && record->LoadStartedAtSeconds >= 0.0
                ? now - record->LoadStartedAtSeconds : -1.0;
            SDK::USceneComponent* root = (*NativeApi::Functions().Mapped.ActorRootComponent.In(pawn));
            const bool rootAvailable = root != nullptr;
            SDK::FVector position{};
            bool positionAvailable = false;
            if (rootAvailable)
            {
                position = root->K2_GetComponentLocation();
                positionAvailable = std::isfinite(position.X) && std::isfinite(position.Y)
                    && std::isfinite(position.Z);
            }
            bool forgottenInside = false;
            const bool forgottenAvailable = FE1Facility::TryReadPlayerMembership(pawn, forgottenInside);
            const bool facilityAvailable = positionAvailable;
            const bool facilityInside = facilityAvailable && FE1Facility::ContainsActor(pawn);
            const bool trappedAvailable = positionAvailable;
            const auto recoveryDefinitions = FE1PlayerRecoveryCatalog::Definitions();
            const bool trappedInside = trappedAvailable
                && std::find_if(recoveryDefinitions.begin(), recoveryDefinitions.end(),
                    [&position](const PlayerRecoveryDefinition& definition)
                    {
                        return PlayerRecoveryPolicy::Contains(definition,
                            position.X, position.Y, position.Z);
                    }) != recoveryDefinitions.end();
            const bool protectionPending = NeedsFacilityProtection(pawn);
            const bool stateChanged = !record->StateObserved || record->LastRoot != root
                || record->LastProtectionPending != protectionPending
                || record->LastRootAvailable != rootAvailable
                || record->LastForgottenAvailable != forgottenAvailable
                || (forgottenAvailable && record->LastForgottenInside != forgottenInside)
                || record->LastFacilityAvailable != facilityAvailable
                || (facilityAvailable && record->LastFacilityInside != facilityInside)
                || record->LastTrappedAvailable != trappedAvailable
                || (trappedAvailable && record->LastTrappedInside != trappedInside);
            const bool periodicSample = protectionPending && (record->LastSampleSeconds < 0.0
                || now < 0.0 || now - record->LastSampleSeconds >= SamplePeriodSeconds);
            if (stateChanged || periodicSample)
            {
                char positionX[32] = "n/a";
                char positionY[32] = "n/a";
                char positionZ[32] = "n/a";
                if (positionAvailable)
                {
                    std::snprintf(positionX, sizeof(positionX), "%.3f", position.X);
                    std::snprintf(positionY, sizeof(positionY), "%.3f", position.Y);
                    std::snprintf(positionZ, sizeof(positionZ), "%.3f", position.Z);
                }
                char savedPosition[128]{};
                FormatDebugSavedPosition(*record, savedPosition, sizeof(savedPosition));
                const char* description = stateChanged
                    ? "Player restoration state changed"
                    : "Player restoration remains unresolved";
                LOG_INFO("Replay: %s: admissionId = unavailable, controllerId = unavailable, pawnId = %llu, elapsedLogin = unavailable, elapsedLoad = %.3f, world = %p, controller = unavailable, pawn = %p, possession = unavailable, root = %s, position = %s, worldPosition = (%s, %s, %s), forgottenEngine = %s, facility = %s, trappedRegion = %s, savedPosition = %s, movementState = unavailable, streamingFloor = unavailable, completionBoundary = unavailable, facilityProtection = %s",
                    description,
                    static_cast<unsigned long long>(record->Id), observationAge, world, pawn,
                    rootAvailable ? "available" : "unavailable",
                    positionAvailable ? "available" : "unavailable", positionX, positionY, positionZ,
                    forgottenAvailable ? (forgottenInside ? "inside" : "outside") : "unavailable",
                    facilityAvailable ? (facilityInside ? "inside" : "outside") : "unavailable",
                    trappedAvailable ? (trappedInside ? "inside" : "outside") : "unavailable",
                    savedPosition, protectionPending ? "retained" : "none");
                if (periodicSample)
                {
                    record->LastSampleSeconds = now;
                }
            }
            record->LastProtectionPending = protectionPending;
            record->LastRoot = root;
            record->LastRootAvailable = rootAvailable;
            record->LastForgottenAvailable = forgottenAvailable;
            record->LastForgottenInside = forgottenInside;
            record->LastFacilityAvailable = facilityAvailable;
            record->LastFacilityInside = facilityInside;
            record->LastTrappedAvailable = trappedAvailable;
            record->LastTrappedInside = trappedInside;
            record->StateObserved = true;
            if (!protectionPending)
            {
                RetireDebugPawn(pawn);
            }
        }
    }
}
#endif
}
