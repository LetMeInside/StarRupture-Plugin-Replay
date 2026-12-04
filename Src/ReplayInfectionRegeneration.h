/**
 * Stages and commits the FE1 actor-backed infection record reset.
 * It only borrows the admitted Client world and mutates its native save map.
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

    /** Snapshots and validates all authored records before any facility mutation occurs. */
    bool Prepare(SDK::UWorld* world);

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

    /** Stores the staged state of one authored placement without retaining any actor. */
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

    /** Counts destroyed, intact, and absent records after the snapshot is complete. */
    void CountCapturedTargets();

    /** Rejects a reset if any catalog cyst actor is resident in this world. */
    bool ConfirmNoResidentTargets(SDK::UWorld* world, std::size_t* residentTargets) const;

    /** Verifies the authoritative map has not changed since preparation. */
    bool MatchesPreparedRecords(SDK::ACrGameStateBase* gameState, bool afterCommit) const;

    /** Counts captured destroyed targets whose live native records now contain false. */
    std::size_t CountRestoredRecords() const;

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
    std::chrono::steady_clock::time_point _started;
    std::size_t _resolved = 0;
    std::size_t _destroyed = 0;
    std::size_t _alreadyIntact = 0;
    std::size_t _absentIntact = 0;
    std::size_t _restored = 0;
    std::size_t _nativeWrites = 0;
    std::size_t _targetRecords = 0;
    std::size_t _excluded = 0;
    std::size_t _failures = 0;
    std::size_t _recordsBefore = 0;
    bool _prepared = false;
    bool _unrelatedPreserved = false;
};
}
#endif
