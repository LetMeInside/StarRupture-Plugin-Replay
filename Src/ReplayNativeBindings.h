/**
 * Owns Replay's controlled ordinary-spawner admission, native reset bindings,
 * and copied world-local GUID evidence without retaining actor references.
 */
#pragma once

#include <array>
#include <cstddef>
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
#include "plugin_interface.h"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace SDK
{
    class AActor;
    class ACrGameStateBase;
    class ACrCharacterPlayerBase;
    class ACrAISpawner;
    class UWorld;
    class UMassEnemySpawnSubsystem;
    class UMassEnemyAiHandlerSubsystem;
    class UCrAISpawnRequestSubsystem;
    struct FGuid;
    struct FMegamachineTimelineDeviceSaveData;
}

/**
 * Resolves the standalone occupancy predicate and observes admitted facility
 * spawners when their native actor lifecycle makes them available.
 */
class ReplayNativeBindings final
{
public:
    /** Resolves mandatory Client predicates while ModLoader's scanner is valid. */
    /** @param self Plugin identity passed to the version-map resolver. */
    /** @param scanner Version map and initialization-time resolver. */
    /** @return True when every required Client binding is available. */
    static bool ResolveRequiredBindings(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Resolves a ModLoader map key with its matched native fallback fingerprint. */
    static std::uintptr_t ResolveNativeAddress(IPluginHookScanner* scanner,
        const IPluginSelf* self, const char* key, const char* pattern, int kind);

    /** Resolves a native function by following one matched in-function call site. */
    static std::uintptr_t ResolveNativeCallTarget(IPluginHookScanner* scanner,
        const IPluginSelf* self, const char* key, const char* callerPattern,
        int kind, std::int32_t callInstructionOffset);

    /** Resolves one field or class-size row through the interface 72 scanner contract. */
    static bool ResolveNativeField(IPluginHookScanner* scanner, const IPluginSelf* self,
        const char* key, const char* className, const char* member, std::uint32_t flags,
        std::uint32_t size, std::int32_t builtOffset,
        const PluginFieldCandidate* candidates, std::uint32_t candidateCount,
        std::int32_t* offset, std::uint32_t* resolvedSize);

    /** Caches runtime interfaces after ModLoader populates self->hooks. */
    /** @param self Live plugin interfaces available after the load-hook phase. */
    /** @return True when the runtime world accessor is available. */
    static bool InitializeRuntime(IPluginSelf* self);

    /** Clears transient admission and binding state during shutdown. */
    static void Shutdown();

    /** Associates save-load eligibility evaluation with the current world. */
    static void MarkSaveLoadRearmPending();

    /** Consumes the matching save-load request and admits only completed saves. */
    static void StartPendingSaveLoadRearm();

    /** Runs the coordinated ordinary-spawner proof for one explicitly supplied world. */
    /** @param world The candidate authoritative world; it is revalidated at entry. */
    /** @return True when the complete proof batch was applied and verified. */
    static bool ResetOrdinarySpawnerBatch(SDK::UWorld* world);

    /** Observes a callback-supplied actor only when it is a bounded FE spawner. */
    /** @param actor Actor supplied synchronously by ModLoader's BeginPlay callback. */
    static void ObserveFacilitySpawnerBeginPlay(SDK::AActor* actor);

    /** Clears pending and admitted state for the ending world. */
    /** @param world World being torn down, or null during plugin shutdown. */
    static void CancelSaveLoadRearm(SDK::UWorld* world);

private:
    /** Describes the local player's facility occupancy result. */
    enum class OccupancyResult
    {
        Unknown,
        Outside,
        Inside
    };

    /** Gets GWorld through ModLoader's supported SDK-global interface. */
    static SDK::UWorld* CurrentWorld();

    /** Evaluates a pending request only after ModLoader dispatches to the game thread. */
    static void RunPendingSaveLoadEvaluation(void* context);

    /** Resolves all Client Mass handler, manager and entity-validation bindings. */
    static bool ResolveMassAdmissionBindings(IPluginSelf* self,
        IPluginHookScanner* scanner);

    /** Resolves the native request subsystem and its validated request set layout. */
    static bool ResolvePendingRequestBindings(IPluginSelf* self,
        IPluginHookScanner* scanner);

    /** Resolves the authoritative finished-set and per-GUID unregister contracts. */
    static bool ResolveOrdinarySpawnerBindings(IPluginSelf* self,
        IPluginHookScanner* scanner);

    /** Applies save-load eligibility and invokes the reset's independent batch entry point. */
    static void EvaluatePendingSaveLoad();

    /** Marks and validates the one authoritative reset attempt for this world. */
    static bool AdmitOrdinarySpawnerBatch(SDK::UWorld* world);

    /** Resolves live target and preservation snapshots before any mutation. */
    static bool PrepareOrdinarySpawnerBatch(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem** subsystem, void** finishedSpawnerGuids,
        std::size_t* matchingBefore,
        std::vector<std::array<std::uint32_t, 4>>* selectedGuids,
        std::vector<std::array<std::uint32_t, 4>>* unrelatedGuids);

    /** Reports why an otherwise valid catalog batch had no live completed records. */
    static void ReportEmptyFinishedSpawnerBatch(SDK::UWorld* world);

    /** Counts selected GUIDs still registered in the authoritative Mass handler map. */
    static bool InspectRegisteredSpawnerEntities(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* validSpawnerEntities,
        std::size_t* invalidSpawnerHandles);

    /** Checks selected GUIDs in the authoritative request queue without consuming work. */
    static bool InspectPendingSpawnRequests(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* pendingSelectedRequests);

    /** Resolves the request set in the supplied authoritative world's request subsystem. */
    static bool ReadLiveSpawnRequestSet(SDK::UWorld* world, void** requestSet);

    /** Counts queued requests belonging to the selected catalog GUIDs. */
    static std::size_t CountPendingSelectedRequests(const void* requestSet,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);

    /** Resolves the handler map instance directly from the supplied authoritative world. */
    static bool ReadLiveSpawnerMap(SDK::UWorld* world, void** spawners);

    /** Reads the manager pointer from the validated world Mass entity subsystem field. */
    static bool ReadWorldMassEntityManager(SDK::UWorld* world, void** entityManager);

    /** Counts selected handler entries and validates each mapped Mass handle. */
    static void CountSelectedSpawnerEntityStates(const void* spawners, void* entityManager,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* validSpawnerEntities, std::size_t* invalidSpawnerHandles);

    /** Checks whether the loaded save contains the known completed facility. */
    static bool IsCompletedSaveEligible(SDK::UWorld* world);

    /** Reads global completion from its existing authoritative GameState owner. */
    static bool IsForgottenEngineActive(SDK::ACrGameStateBase* gameState, bool* active);

    /** Checks whether the single standalone local player is inside the facility. */
    static OccupancyResult ReadLocalPlayerOccupancy(SDK::UWorld* world);

    /** Finds the original station's pre-existing persistent timeline record. */
    static bool ReadStationRecord(SDK::ACrGameStateBase* gameState,
        SDK::FMegamachineTimelineDeviceSaveData** record);

    /** Checks a native base class by walking only the supplied actor's class chain. */
    static bool IsActorClass(const SDK::AActor* actor, const char* className);

    /** Checks the actor root's world position against the configured facility box. */
    static bool IsInsideFacilityBounds(const SDK::AActor* actor);

    /** Reads the native SpawnerGuid property from the callback-supplied spawner. */
    static bool ReadSpawnerGuid(const SDK::ACrAISpawner* spawner, SDK::FGuid* spawnerGuid);

    /** Checks the supplied pawn's reflected superclass chain for the native player type. */
    static bool IsForgottenEnginePlayerClass(const SDK::AActor* actor);

    /** Compares native GUID words without invoking object lookup helpers. */
    static bool EqualGuid(const SDK::FGuid& left, const SDK::FGuid& right);

    /** Tests whether a copied four-word GUID has already been observed this world. */
    static bool HasObservedSpawnerGuid(const SDK::FGuid& spawnerGuid);

    /** Checks whether this native GUID belonged to the verified reset batch. */
    static bool WasResetSpawnerGuid(const SDK::FGuid& spawnerGuid);

    /** Captures the unresolved authored actor and unrelated observed GUID independently. */
    static void ObserveUnresolvedIdentity(SDK::AActor* actor,
        const SDK::FGuid& spawnerGuid);

    /** Reports selected spawner native state at its original BeginPlay path after a reset. */
    static void ObserveResetSpawnerBeginPlay(SDK::AActor* actor,
        const SDK::FGuid& spawnerGuid);

    /** Retains only copied native GUID words for preflight residency evidence. */
    static void RecordObservedSpawnerGuid(const SDK::FGuid& spawnerGuid);

    /** Resolves the live finished set from the validated native subsystem layout. */
    static bool ReadFinishedSpawnerGuids(SDK::UMassEnemySpawnSubsystem* subsystem,
        void** finishedSpawnerGuids);

    /** Copies the selected live catalog intersection and unrelated finished snapshot. */
    static bool CaptureFinishedGuidBatch(const void* finishedSpawnerGuids,
        std::size_t* matchingBefore,
        std::vector<std::array<std::uint32_t, 4>>* selectedGuids,
        std::vector<std::array<std::uint32_t, 4>>* unrelatedGuids);

    /** Applies a fully admitted batch and captures global progression before mutation. */
    static bool ApplyAdmittedReset(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& unrelatedGuids);

    /** Denies the batch unless every independently supported clean-case check passes. */
    static bool PreflightOrdinarySpawnerBatch(SDK::UWorld* world,
        std::size_t matchingFinishedRecords,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);

    /** Requires all selected ordinary spawner actors to be nonresident. */
    static bool ConfirmNoResidentCatalogActors(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);

    /** Requires selected spawner registrations and pending requests to be absent. */
    static bool ConfirmNoNativeSpawnerWork(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);

    /** Validates the current authoritative game-thread and finished-set snapshot gates. */
    static bool CanInspectOrdinarySpawnerBatch(SDK::UWorld* world,
        std::size_t matchingFinishedRecords,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);

    /** Enumerates actor arrays only in currently resident catalog facility cells. */
    static bool InspectCatalogActorResidency(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* residentCatalogActors);

    /** Checks native spawner actors in one already-resident level actor array. */
    static bool InspectOneResidentLevelActors(const void* actorsArray,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* residentCatalogActors);

    /** Counts catalog GUIDs in a live finished set without consulting save data. */
    static std::size_t CountFinishedCatalogGuids(const void* finishedSpawnerGuids);

    /** Removes the preflighted batch through the original native per-GUID operation. */
    static bool ApplyFinishedSpawnerReset(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& unrelatedGuids,
        bool globalActiveBefore, int32_t radiationBefore);

    /** Verifies target removal, unrelated preservation and global progression after mutation. */
    static bool VerifyFinishedSpawnerReset(SDK::UWorld* world,
        void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& unrelatedGuids,
        std::size_t removed, bool globalActiveBefore, int32_t radiationBefore);

    /** Counts a GUID snapshot's values in the live finished set. */
    static std::size_t CountGuidSnapshot(const void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& guids);

    /** Captures all live finished GUID words outside the ordinary proof catalog. */
    static std::vector<std::array<std::uint32_t, 4>> SnapshotUnrelatedFinishedGuids(
        const void* finishedSpawnerGuids);

    static IPluginSelf* _self;
    static bool _nativeBindingsResolved;
    static bool _saveLoadRearmPending;
    static bool _resetBatchAttempted;
    static bool _resetBatchApplied;
    static bool _runtimeEvaluationQueued;
    static SDK::UWorld* _pendingRearmWorld;
    static SDK::UWorld* _eligibleWorld;
    static SDK::UWorld* _resetBatchWorld;
    static std::vector<std::array<std::uint32_t, 4>> _observedSpawnerGuids;
    static std::vector<std::array<std::uint32_t, 4>> _resetSpawnerGuids;
};
