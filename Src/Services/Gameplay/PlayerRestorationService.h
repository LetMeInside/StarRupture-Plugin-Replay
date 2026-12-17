/** Declares event-driven admission and position-readiness observation for authoritative occupancy. */
#pragma once

#include "Native/NativeApi.h"
#include "Services/Gameplay/ConnectionAdmissionPolicy.h"
#include "Services/Gameplay/PlayerRestorationWorldPolicy.h"
#include "plugin_interface.h"
#include <cstddef>
#include <cstdint>
#include <vector>
#ifdef _DEBUG
#include <atomic>
#endif

namespace SDK
{
    class ACrCharacterPlayerBase;
    class ACrGameModeBase;
    class AActor;
    class APlayerController;
    class UNetConnection;
    class USceneComponent;
    class UWorld;
    struct FCrCharacterPlayerBaseSaveDataPerPlayer;
    class ACrGameStateBase;
    struct FUniqueNetIdRepl;
    template <typename Signature> class TDelegate;
}

namespace Replay
{
/** Hooks native login and saved-character loading while unresolved restoration stays protected. */
class PlayerRestorationService final
{
public:
    /** Installs required native observers before joining characters can be classified Outside. */
    static bool Initialize(IPluginSelf* self);

    /** Removes native observers and clears borrowed world and pawn identities. */
    static void Shutdown();

    /** Transfers native login identity to controller-owned pending restoration at PostLogin. */
    static void OnPlayerJoined(void* controller, SDK::UWorld* world);

    /** Retires controller and pawn protection; connection identity retires at native cleanup. */
    static void OnPlayerLeft(void* controller);

    /** Clears all pending identities when their authoritative world ends. */
    static void OnWorldEnding(SDK::UWorld* world);

    /** Reports whether the controller has no unresolved FE1 restoration protection. */
    static bool IsRestored(const SDK::AActor* pawn);

    /** Confirms position readiness for a controller's current possessed pawn. */
    static bool IsRestoredForController(SDK::APlayerController* controller,
        const SDK::AActor* pawn);

    /** Confirms this controller's pawn reached its saved FE1 destination. */
    static bool HasArrivedAtSavedFacilityDestination(SDK::APlayerController* controller,
        const SDK::AActor* pawn);

    /** Reports login attempts and joined players whose authoritative position is unresolved. */
    static bool HasPendingRestoration(const SDK::UWorld* world);

    /** Retires saved-position protection after facility or native transform arrival. */
    static void ObserveFacilityDestinations(SDK::UWorld* world);

#ifdef _DEBUG
    /** Samples only unresolved admission and restoration records from Replay's existing tick. */
    static void ObservePendingDebug(SDK::UWorld* world);
#endif

private:
    /** Retains only the joined controller and pawn whose readiness is unresolved. */
    struct PendingController
    {
        void* Controller = nullptr;
        SDK::AActor* Pawn = nullptr;
#ifdef _DEBUG
        std::uint64_t DiagnosticId = 0;
        std::uint64_t AdmissionId = 0;
        double JoinedAtSeconds = -1.0;
        double LastSampleSeconds = -1.0;
        SDK::AActor* LastObservedPawn = nullptr;
#endif
    };

#ifdef _DEBUG
    struct DebugAdmission
    {
        SDK::UWorld* World = nullptr;
        std::vector<std::uint8_t> Identity;
        std::uint64_t Id = 0;
        double ArmedAtSeconds = -1.0;
        double LastSampleSeconds = -1.0;
        SDK::UNetConnection* Connection = nullptr;
        void* Controller = nullptr;
        std::uint64_t ConnectionId = 0;
        std::uint64_t ControllerId = 0;
        std::uint64_t PawnId = 0;
        bool PendingAttempt = true;
        bool CleanupObserved = false;
        bool ControllerDeparted = false;
    };

    struct DebugPawn
    {
        SDK::AActor* Pawn = nullptr;
        std::uint64_t Id = 0;
        double LoadStartedAtSeconds = -1.0;
        double LastSampleSeconds = -1.0;
        SDK::USceneComponent* LastRoot = nullptr;
        bool StateObserved = false;
        bool LastProtectionPending = false;
        bool LastRootAvailable = false;
        bool LastForgottenAvailable = false;
        bool LastForgottenInside = false;
        bool LastFacilityAvailable = false;
        bool LastFacilityInside = false;
        bool LastTrappedAvailable = false;
        bool LastTrappedInside = false;
        bool SavedLookupCompleted = false;
        bool SavedPositionKnown = false;
        double SavedPositionX = 0.0;
        double SavedPositionY = 0.0;
        double SavedPositionZ = 0.0;
    };

    /** Returns monotonic diagnostic time for elapsed logging and periodic sampling. */
    static double DebugClockSeconds();

    /** Assigns a process-local identifier to a new login, controller or pawn record. */
    static std::uint64_t NextDebugId();

    /** Finds the pending saved-load diagnostic for a pawn, creating it only when requested. */
    static DebugPawn* FindDebugPawn(SDK::AActor* pawn, bool create, double loadStartedAt);

    /** Retires only the resolved pawn's diagnostic snapshot. */
    static void RetireDebugPawn(const SDK::AActor* pawn);

    /** Formats the captured native saved position or its lookup status for diagnostics. */
    static void FormatDebugSavedPosition(const DebugPawn& record, char* output, std::size_t capacity);

    /** Finds one unhanded admission attempt matching this world and copied identity. */
    static DebugAdmission* FindDebugAdmission(SDK::UWorld* world,
        const std::vector<std::uint8_t>& identity);

    static std::atomic<std::uint64_t> _nextDebugId;
    static std::vector<DebugAdmission> _debugAdmissions;
    static std::vector<DebugPawn> _debugPawns;
#endif

    /** Reads the native-owned saved record only during the matching character load. */
    static bool __fastcall GetCharacterPlayerSaveDataDetour(SDK::ACrGameStateBase* gameState,
        SDK::ACrCharacterPlayerBase* character, SDK::FCrCharacterPlayerBaseSaveDataPerPlayer& data);

    /** Calls native saved-character loading after arming the pawn's unresolved-operation barrier. */
    static void __fastcall LoadPlayerCharacterDataDetour(
        SDK::ACrCharacterPlayerBase* character, bool& firstFlag, bool& secondFlag);

    /** Arms the exact identity supplied to native asynchronous login admission. */
    static void __fastcall PreLoginAsyncDetour(SDK::ACrGameModeBase* gameMode,
        const UC::FString& address, const UC::FString& options,
        const SDK::FUniqueNetIdRepl& playerId,
        const SDK::TDelegate<void(const UC::FString&)>& completion);

    /** Retires a pending admission identity when native connection teardown starts. */
    static void __fastcall NetConnectionCleanUpDetour(SDK::UNetConnection* connection);

    /** Copies the network identity bytes shared by PreLoginAsync and UNetConnection::PlayerId. */
    static bool CopyLoginIdentity(const SDK::FUniqueNetIdRepl& playerId,
        std::vector<std::uint8_t>& identity);

    /** Returns whether one pawn has an unqualified saved-character position operation. */
    static bool HasPendingPosition(const SDK::AActor* pawn);

    /** Checks whether this pawn's saved destination still needs FE1 protection. */
    static bool NeedsFacilityProtection(const SDK::AActor* pawn);

    struct PendingPosition
    {
        SDK::AActor* Pawn = nullptr;
        SavedFacilityDestination Destination = SavedFacilityDestination::Unknown;
        bool Arrived = false;
        bool SavedPositionKnown = false;
        double SavedPositionX = 0.0;
        double SavedPositionY = 0.0;
        double SavedPositionZ = 0.0;
    };

    /** Checks whether one saved position still blocks FE1 recovery or vacancy. */
    static bool NeedsFacilityProtection(const PendingPosition& position);

    /** Reports whether a controller still owns unresolved join protection. */
    static bool HasPendingController(const SDK::APlayerController* controller);

    /** Resolves a validated UNetConnection from the controller's UPlayer object. */
    static SDK::UNetConnection* AsNetConnection(SDK::APlayerController* controller);

    /** Installs the matching login, connection teardown and saved-character load observers. */
    static bool InstallNativeHooks(IPluginSelf* self);

    /** Records a saved-character load without treating its return as position readiness. */
    static void RecordUnresolvedRestoreOperation(SDK::ACrCharacterPlayerBase* character);

    static IPluginSelf* _self;
    static HookHandle _hook;
    static HookHandle _savedDataHook;
    static HookHandle _preLoginHook;
    static HookHandle _connectionCleanUpHook;
    static NativeApi::GetCharacterPlayerSaveDataFunction _originalSavedData;
    static NativeApi::LoadPlayerCharacterDataFunction _original;
    static NativeApi::PreLoginAsyncFunction _originalPreLoginAsync;
    static NativeApi::NetConnectionCleanUpFunction _originalNetConnectionCleanUp;
    static SDK::UWorld* _world;
    static std::vector<PendingPosition> _pendingPositionPawns;
    static std::vector<PendingController> _pendingControllers;
    static ConnectionAdmissionPolicy _connectionPolicy;
};
}
