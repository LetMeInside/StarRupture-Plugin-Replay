/**
 * Stages and commits FE1 cyst and selected infection-area-volume records.
 * It borrows the admitted Client world and uses the native infection save-map writer.
 */
#pragma once

#ifdef MODLOADER_CLIENT_BUILD
#include "ReplayInfectionCatalog.h"
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

struct IPluginSelf;
struct IPluginHookScanner;
namespace SDK
{
class AActor;
class ACrGameStateBase;
struct FGuid;
struct FInfectionActorSaveData;
class UWorld;
}

namespace Replay
{
/** Owns one validated FE1 infection batch on the admitted game thread. */
class ReplayInfectionRegeneration final
{
public:
    /** Reports whether every staged infection value passed post-commit verification. */
    struct CommitResult
    {
        bool Succeeded = false;
        std::size_t RestoredRecords = 0;
        std::size_t RestoredAreaVolumeRecords = 0;
        std::size_t NativeWrites = 0;
    };

    /** Resolves the matched Client native save-map operation through ModLoader or its fingerprint. */
    static bool ResolveBindings(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Starts bounded accounting for one reset admitted by ReplayNativeBindings. */
    ReplayInfectionRegeneration();

    /** Reports target counts, preserved records, failures, and elapsed processing time. */
    ~ReplayInfectionRegeneration();

    ReplayInfectionRegeneration(const ReplayInfectionRegeneration&) = delete;
    ReplayInfectionRegeneration& operator=(const ReplayInfectionRegeneration&) = delete;

    /** Snapshots authored records; world is admitted Client state and the flag selects door controllers. */
    bool Prepare(SDK::UWorld* world, bool includeDoorProgressionVolumes);

    /** Confirms the world and every snapshotted record still match before reset commit. */
    bool ValidatePreparedState() const;

    /** Writes false only to existing destroyed targets and reports observed post-commit state. */
    CommitResult Commit();

private:
    /** Stores one saved infection key and its original destruction value. */
    struct RecordSnapshot
    {
        std::array<std::uint32_t, 4> Guid{};
        bool WasDestroyed = false;
    };

    /** Stores one authored cyst or controller record without retaining a streamed actor. */
    struct Target
    {
        std::array<std::uint32_t, 4> Guid{};
        bool HasRecord = false;
        bool WasDestroyed = false;
    };

    /** Native Client ABI and process-lifetime function binding. */
    struct Native;
    static Native _native;

    /** Captures the live map and associates records only with cataloged GUIDs. */
    bool CaptureRecords(SDK::ACrGameStateBase* gameState);

    /** Clears per-target snapshot flags before another map association pass. */
    void ResetCapturedTargets();

    /** Associates one native save-map GUID and value with its selected authored placement. */
    bool AssociateRecord(const SDK::FGuid& guid,
        const SDK::FInfectionActorSaveData& saveData);

    /** Counts destroyed, intact, and absent records after the snapshot is complete. */
    void CountCapturedTargets();

    /** Rejects a reset if selected cyst or controller actors are resident in this world. */
    bool ConfirmNoResidentTargets(SDK::UWorld* world, std::size_t* residentTargets) const;

    /** Verifies the authoritative map has not changed since preparation. */
    bool MatchesPreparedRecords(SDK::ACrGameStateBase* gameState, bool afterCommit) const;

    /** Counts captured destroyed targets whose live native records now contain false. */
    std::size_t CountRestoredRecords() const;

    /** Counts captured destroyed controller records whose live native values now contain false. */
    std::size_t CountRestoredAreaVolumeRecords() const;

    /** Writes false for existing destroyed entries in targets[0..targetCount). */
    void ResetDestroyedTargets(Target* targets, std::size_t targetCount);

    /** Finds guid in either catalog and reports whether its index is an area volume. */
    std::size_t FindTargetIndex(const std::array<std::uint32_t, 4>& guid,
        bool* isAreaVolume) const;

    /** Returns an immutable target by catalog index and actor category. */
    const Target* GetTarget(std::size_t targetIndex, bool isAreaVolume) const;

    /** Returns a mutable target by catalog index and actor category. */
    Target* GetTarget(std::size_t targetIndex, bool isAreaVolume);

    /** Confirms the original actor GUID is absent from every resident target cell. */
    bool IsResidentTargetActor(const SDK::AActor* actor) const;

    /** Copies native FGuid words into stable plugin-owned storage. */
    static std::array<std::uint32_t, 4> CopyGuid(const SDK::FGuid& guid);

    /** Finds the original or post-commit value for one captured GUID. */
    bool FindExpectedRecord(const std::array<std::uint32_t, 4>& guid,
        bool afterCommit, bool* expectedWasDestroyed) const;

    /** Logs one rejected preflight and increments the bounded failure counter. */
    bool Fail(const char* reason);

    SDK::UWorld* _world = nullptr;
    SDK::ACrGameStateBase* _gameState = nullptr;
    std::vector<RecordSnapshot> _records;
    std::array<Target, ReplayInfectionCatalog::Placements.size()> _targets{};
    std::array<Target, ReplayInfectionCatalog::DoorProgressionVolumes.size()> _areaVolumeTargets{};
    std::chrono::steady_clock::time_point _started;
    std::size_t _resolved = 0;
    std::size_t _destroyed = 0;
    std::size_t _alreadyIntact = 0;
    std::size_t _absentIntact = 0;
    std::size_t _restored = 0;
    std::size_t _nativeWrites = 0;
    std::size_t _targetRecords = 0;
    std::size_t _volumeRecords = 0;
    std::size_t _volumeResolved = 0;
    std::size_t _volumeDestroyed = 0;
    std::size_t _volumeAlreadyIntact = 0;
    std::size_t _volumeAbsentIntact = 0;
    std::size_t _volumeRestored = 0;
    std::size_t _excluded = 0;
    std::size_t _failures = 0;
    std::size_t _recordsBefore = 0;
    bool _prepared = false;
    bool _includeDoorProgressionVolumes = false;
    bool _unrelatedPreserved = false;
};
}
#endif
