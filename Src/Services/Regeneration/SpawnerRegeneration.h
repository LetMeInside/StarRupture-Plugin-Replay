/** Declares bounded inspection and reset of a caller-selected native spawner GUID batch. */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

struct IPluginSelf;
namespace UC
{
    template<typename ArrayElementType>
    class TArray;
}
namespace SDK
{
    class AActor;
    class ACrGameStateBase;
    class UMassEnemySpawnSubsystem;
    class UWorld;
    struct FMassEntityHandle;
}

namespace Replay
{
/** Supplies a facility's native finished-GUID policy, residency cells and completion read. */
struct SpawnerResetSelection
{
    std::size_t AuthoredGuidCount;
    bool (*ShouldResetFinishedGuid)(std::uint32_t, std::uint32_t,
        std::uint32_t, std::uint32_t, bool);
    bool (*IsResidentCell)(std::string_view);
    bool (*ReadCompletion)(SDK::ACrGameStateBase*, bool*);
};

/** Inspects and mutates selected native spawner state at the caller's admitted reset boundary. */
class SpawnerRegeneration final
{
public:
    /** Borrows loader interfaces and stores the supplied selection policy by value. */
    SpawnerRegeneration(IPluginSelf* self, SpawnerResetSelection selection);
    /** Releases the temporary batch of borrowed native handles. */
    ~SpawnerRegeneration();

    /** Captures the live subsystem and selected and unrelated finished GUIDs. */
    bool PrepareSpawnerBatch(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem** subsystem, void** finishedSpawnerGuids,
        std::size_t* matchingBefore,
        std::vector<std::array<std::uint32_t, 4>>* selectedGuids,
        std::vector<std::array<std::uint32_t, 4>>* preservedGuids,
        bool disableCommonAliens);
    /** Checks current-world and game-thread authority, residency and pending work. */
    bool PreflightSpawnerBatch(SDK::UWorld* world,
        std::size_t matchingFinishedRecords,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        bool retireCompletedSpawners = false);
    /** Checks inactive timeline-owned spawners without requiring ordinary finished markers. */
    bool PreflightInactiveSpawnerRetirement(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);
    /** Retires inactive timeline-owned spawners and verifies native observer cleanup. */
    bool RetireInactiveSpawnerBatch(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);
    /** Unregisters selected native GUIDs and verifies live records and progression. */
    bool ApplyFinishedSpawnerReset(SDK::UWorld* world,
        SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
        bool globalActiveBefore, int32_t radiationBefore);
    /** Borrows the validated live finished set belonging to the supplied subsystem. */
    bool ReadFinishedSpawnerGuids(SDK::UMassEnemySpawnSubsystem* subsystem,
        void** finishedSpawnerGuids);
    /** Counts the supplied GUIDs that still appear in the live finished set. */
    std::size_t CountGuidSnapshot(const void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& guids);
    /** Counts matching valid and invalid Mass registrations in the supplied world. */
    bool InspectRegisteredSpawnerEntities(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* validSpawnerEntities, std::size_t* invalidSpawnerHandles);
    /** Counts pending native requests matching the supplied GUIDs. */
    bool InspectPendingSpawnRequests(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* pendingSelectedRequests);
    /** Borrows the entity-manager pointer from the validated world subsystem. */
    bool ReadWorldMassEntityManager(SDK::UWorld* world,
        void** entityManager);

private:
    /** Copies selected and preserved finished GUIDs from the validated live set. */
    bool CaptureFinishedGuidBatch(const void* finishedSpawnerGuids,
        std::size_t* matchingBefore,
        std::vector<std::array<std::uint32_t, 4>>* selectedGuids,
        std::vector<std::array<std::uint32_t, 4>>* preservedGuids,
        bool disableCommonAliens);
    /** Counts finished records admitted by the supplied selection policy. */
    std::size_t CountFinishedCatalogGuids(const void* finishedSpawnerGuids,
        bool disableCommonAliens);
    /** Rejects a batch with a resident target actor or unreadable residency evidence. */
    bool ConfirmNoResidentCatalogActors(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);
    /** Checks requests separately from registrations and stages permitted native retirement. */
    bool PrepareNativeSpawnerWork(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        bool retireCompletedSpawners);
#ifdef MODLOADER_CLIENT_BUILD
    /** Stages only valid, matching finished native owners with zero active AI. */
    bool PrepareCompletedSpawnerRetirement(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);
    /** Stages exact spawner fragments with no active AI, optionally requiring completion. */
    bool PrepareSpawnerRetirement(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        bool requireFinishedFlag);
    /** Destroys selected handles through Mass and verifies observer cleanup before rearming GUIDs. */
    bool RetirePreparedSpawners(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);
#endif
    /** Verifies the current-world, game-thread and finished GUID count gates. */
    bool CanInspectSpawnerBatch(SDK::UWorld* world,
        std::size_t matchingFinishedRecords,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);
    /** Borrows the native request set from the matched world subsystem. */
    bool ReadLiveSpawnRequestSet(SDK::UWorld* world, void** requestSet);
    /** Counts requests whose native spawner key appears in the supplied selection. */
    std::size_t CountPendingSelectedRequests(const void* requestSet,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids);
    /** Borrows the validated native handler map from the matched world subsystem. */
    bool ReadLiveSpawnerMap(SDK::UWorld* world, void** spawners);
    /** Counts valid and invalid Mass entity handles associated with selected keys. */
    void CountSelectedSpawnerEntityStates(const void* spawners,
        void* entityManager, const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* validSpawnerEntities, std::size_t* invalidSpawnerHandles);
    /** Scans only resident levels accepted by the supplied package selector. */
    bool InspectCatalogActorResidency(SDK::UWorld* world,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* residentCatalogActors);
    /** Counts selected spawner actors in one loaded level's borrowed actor array. */
    bool InspectOneResidentLevelActors(const UC::TArray<SDK::AActor*>* actors,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        std::size_t* residentCatalogActors);
    /** Copies the GUIDs outside the supplied reset selection before any mutation. */
    std::vector<std::array<std::uint32_t, 4>> SnapshotPreservedFinishedGuids(
        const void* finishedSpawnerGuids, bool disableCommonAliens);
    /** Verifies selected removal, preservation, and unchanged completion and radiation. */
    bool VerifyFinishedSpawnerReset(SDK::UWorld* world,
        void* finishedSpawnerGuids,
        const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
        const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
        std::size_t removed, bool globalActiveBefore, int32_t radiationBefore);

    IPluginSelf* _self;
    SpawnerResetSelection _selection;
#ifdef MODLOADER_CLIENT_BUILD
    std::vector<SDK::FMassEntityHandle> _retainedSpawnerHandles;
#endif
};
}
