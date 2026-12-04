/**
 * Restores FE1 cysts by clearing their destruction value in native GameState save data.
 * Original streamed actors retain their authored health, visuals, collision, and behavior.
 */
#include "ReplayInfectionRegeneration.h"
#include "ReplayNativeBindings.h"
#include "plugin_helpers.h"

#ifdef MODLOADER_CLIENT_BUILD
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
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
/** Holds the matched native GameState writer for the duration of this process. */
struct ReplayInfectionRegeneration::Native
{
    using SaveRawData = void(__fastcall*)(SDK::ACrGameStateBase*, SDK::FGuid,
        SDK::FInfectionActorSaveData);

    SaveRawData SaveInfectionActorRawData = nullptr;
};

ReplayInfectionRegeneration::Native ReplayInfectionRegeneration::_native{};

/** Resolves the Client save helper by its SDK-version map key and unique verified body fingerprint. */
bool ReplayInfectionRegeneration::ResolveBindings(IPluginSelf* self,
    IPluginHookScanner* scanner)
{
    if (self == nullptr || scanner == nullptr)
    {
        return false;
    }

    PluginScanRequest request = PLUGIN_SCAN_REQUEST_INIT;
    request.hookName = "ACrGameStateBase::SaveInfectionActorRawData";
    request.pattern = "44 88 44 24 18 48 83 EC 38 8B 42 0C 0B 42 08 0B 42 04 0B 02 74 28";
    request.kind = PLUGIN_SCAN_FUNCTION_START;
    request.flags = PLUGIN_SCAN_FLAG_MAP_KEY;
    _native.SaveInfectionActorRawData = reinterpret_cast<Native::SaveRawData>(
        scanner->Resolve(self, &request));
    return _native.SaveInfectionActorRawData != nullptr;
}

/** Initializes the target identities and begins elapsed-time accounting. */
ReplayInfectionRegeneration::ReplayInfectionRegeneration()
    : _started(std::chrono::steady_clock::now())
{
    for (std::size_t index = 0; index < _targets.size(); ++index)
    {
        _targets[index].Guid = ReplayInfectionCatalog::Placements[index].Guid;
    }
}

/** Emits one batch summary without logging individual actors or save records. */
ReplayInfectionRegeneration::~ReplayInfectionRegeneration()
{
    const double elapsedMilliseconds = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - _started).count();
    LOG_INFO("Replay: FE1 infection batch catalog=%llu resolved=%llu destroyed=%llu already-intact=%llu absent-intact=%llu records-restored=%llu native-writes=%llu excluded=%llu unrelated-records=%llu unrelated-preserved=%s failures=%llu elapsed=%.2fms",
        static_cast<unsigned long long>(_targets.size()),
        static_cast<unsigned long long>(_resolved),
        static_cast<unsigned long long>(_destroyed),
        static_cast<unsigned long long>(_alreadyIntact),
        static_cast<unsigned long long>(_absentIntact),
        static_cast<unsigned long long>(_restored),
        static_cast<unsigned long long>(_nativeWrites),
        static_cast<unsigned long long>(_excluded),
        static_cast<unsigned long long>(_recordsBefore - _targetRecords),
        _unrelatedPreserved ? "yes" : "not-verified",
        static_cast<unsigned long long>(_failures), elapsedMilliseconds);
}

/** Validates residency and snapshots all infection keys before any reset component commits. */
bool ReplayInfectionRegeneration::Prepare(SDK::UWorld* world)
{
    if (world == nullptr || world->GameState == nullptr
        || _native.SaveInfectionActorRawData == nullptr)
    {
        return Fail("world, GameState, or matched native writer is unavailable");
    }

    _world = world;
    _gameState = static_cast<SDK::ACrGameStateBase*>(world->GameState);
    std::size_t residentTargets = 0;
    if (!ConfirmNoResidentTargets(world, &residentTargets))
    {
        _excluded = residentTargets;
        return Fail("one or more catalog cyst actors are resident or residency could not be inspected");
    }

    if (!CaptureRecords(_gameState))
    {
        return Fail("native infection save map is invalid or contains duplicate catalog keys");
    }

    _prepared = true;
    return true;
}

/** Confirms the admitted world and complete infection map are unchanged before commit. */
bool ReplayInfectionRegeneration::ValidatePreparedState() const
{
    return _prepared && _world != nullptr && _world->GameState == _gameState
        && MatchesPreparedRecords(_gameState, false);
}

/** Applies the native false-state update only to already-destroyed, already-persisted targets. */
ReplayInfectionRegeneration::CommitResult ReplayInfectionRegeneration::Commit()
{
    CommitResult result{};
    if (!_prepared || _world == nullptr || _gameState == nullptr
        || _world->GameState != _gameState || _native.SaveInfectionActorRawData == nullptr)
    {
        ++_failures;
        LOG_ERROR("Replay: FE1 infection commit skipped because its prepared world or save map changed");
        return result;
    }

    for (const Target& target : _targets)
    {
        if (!target.HasRecord || !target.WasDestroyed)
        {
            continue;
        }

        SDK::FInfectionActorSaveData intactState{};
        intactState.bWasDestroyed = false;
        _native.SaveInfectionActorRawData(_gameState,
            SDK::FGuid{static_cast<int32_t>(target.Guid[0]), static_cast<int32_t>(target.Guid[1]),
                static_cast<int32_t>(target.Guid[2]), static_cast<int32_t>(target.Guid[3])},
            intactState);
        ++_nativeWrites;
    }

    _restored = CountRestoredRecords();
    _unrelatedPreserved = MatchesPreparedRecords(_gameState, true);
    if (!_unrelatedPreserved)
    {
        ++_failures;
        LOG_ERROR("Replay: native infection commit verification failed; records-restored=%llu native-writes=%llu",
            static_cast<unsigned long long>(_restored),
            static_cast<unsigned long long>(_nativeWrites));
    }

    result.Succeeded = _unrelatedPreserved;
    result.RestoredRecords = _restored;
    result.NativeWrites = _nativeWrites;
    return result;
}

/** Copies native records and associates each known GUID without changing the map. */
bool ReplayInfectionRegeneration::CaptureRecords(SDK::ACrGameStateBase* gameState)
{
    auto& infectionRecords = gameState->InfectionActors;
    if (!infectionRecords.IsValid())
    {
        return false;
    }

    _records.clear();
    _records.reserve(infectionRecords.Num());
    _recordsBefore = static_cast<std::size_t>(infectionRecords.Num());
    _targetRecords = 0;
    for (Target& target : _targets)
    {
        target.HasRecord = false;
        target.WasDestroyed = false;
    }

    for (const auto& entry : infectionRecords)
    {
        const auto guid = CopyGuid(entry.Key());
        const bool wasDestroyed = entry.Value().bWasDestroyed;
        _records.push_back({guid, wasDestroyed});
        const std::size_t targetIndex = ReplayInfectionCatalog::FindIndex(
            guid[0], guid[1], guid[2], guid[3]);
        if (targetIndex == _targets.size())
        {
            continue;
        }

        Target& target = _targets[targetIndex];
        if (target.HasRecord)
        {
            return false;
        }

        target.HasRecord = true;
        target.WasDestroyed = wasDestroyed;
        ++_targetRecords;
    }

    CountCapturedTargets();
    return true;
}

/** Summarizes one preflight state for each authored placement. */
void ReplayInfectionRegeneration::CountCapturedTargets()
{
    _resolved = _targets.size();
    for (const Target& target : _targets)
    {
        if (!target.HasRecord)
        {
            ++_absentIntact;
        }
        else if (target.WasDestroyed)
        {
            ++_destroyed;
        }
        else
        {
            ++_alreadyIntact;
        }
    }
}

/** Rejects an admitted reset if any catalog cyst is still present in loaded world levels. */
bool ReplayInfectionRegeneration::ConfirmNoResidentTargets(SDK::UWorld* world,
    std::size_t* residentTargets) const
{
    if (world == nullptr || residentTargets == nullptr || world->Levels.Num() == 0)
    {
        return false;
    }

    *residentTargets = 0;
    for (SDK::ULevel* level : world->Levels)
    {
        if (level == nullptr || level->OwningWorld != world)
        {
            return false;
        }

        std::string packageName;
        if (!ReplayNativeBindings::GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        if (packageName != "03JM1CC1FKTV1XF8LLAK33GZ6"
            && packageName != "AYOFNATHQWXWUMWFVMYXDQWOB")
        {
            continue;
        }

        for (SDK::AActor* actor : level->Actors)
        {
            if (actor == nullptr)
            {
                continue;
            }

            if (actor->Class == nullptr)
            {
                return false;
            }

            if (IsResidentTargetActor(actor))
            {
                ++*residentTargets;
            }
        }
    }

    return *residentTargets == 0;
}

/** Checks every saved key and value against the preflight snapshot or the committed target state. */
bool ReplayInfectionRegeneration::MatchesPreparedRecords(
    SDK::ACrGameStateBase* gameState, bool afterCommit) const
{
    const auto& infectionRecords = gameState->InfectionActors;
    if (!infectionRecords.IsValid()
        || static_cast<std::size_t>(infectionRecords.Num()) != _recordsBefore)
    {
        return false;
    }

    for (const auto& entry : infectionRecords)
    {
        const auto guid = CopyGuid(entry.Key());
        const bool wasDestroyed = entry.Value().bWasDestroyed;
        bool expectedWasDestroyed = false;
        if (!FindExpectedRecord(guid, afterCommit, &expectedWasDestroyed)
            || wasDestroyed != expectedWasDestroyed)
        {
            return false;
        }
    }

    return true;
}

/** Counts live false records only for catalog targets that were destroyed at preflight. */
std::size_t ReplayInfectionRegeneration::CountRestoredRecords() const
{
    if (_gameState == nullptr || !_gameState->InfectionActors.IsValid())
    {
        return 0;
    }

    std::size_t restoredRecords = 0;
    for (const auto& entry : _gameState->InfectionActors)
    {
        const auto guid = CopyGuid(entry.Key());
        const std::size_t targetIndex = ReplayInfectionCatalog::FindIndex(
            guid[0], guid[1], guid[2], guid[3]);
        if (targetIndex != _targets.size() && _targets[targetIndex].WasDestroyed
            && !entry.Value().bWasDestroyed)
        {
            ++restoredRecords;
        }
    }

    return restoredRecords;
}

/** Finds the snapshotted value, applying the intended false value after commit to reset targets. */
bool ReplayInfectionRegeneration::FindExpectedRecord(
    const std::array<std::uint32_t, 4>& guid, bool afterCommit,
    bool* expectedWasDestroyed) const
{
    const std::size_t targetIndex = ReplayInfectionCatalog::FindIndex(
        guid[0], guid[1], guid[2], guid[3]);
    if (targetIndex != _targets.size() && afterCommit && _targets[targetIndex].WasDestroyed)
    {
        *expectedWasDestroyed = false;
        return true;
    }

    for (const RecordSnapshot& record : _records)
    {
        if (record.Guid == guid)
        {
            *expectedWasDestroyed = record.WasDestroyed;
            return true;
        }
    }

    return false;
}

/** Compares a resident native actor's authored GUID with the validated FE1 catalog. */
bool ReplayInfectionRegeneration::IsResidentTargetActor(const SDK::AActor* actor) const
{
    if (!ReplayNativeBindings::IsActorClass(actor, "CrInfectionActor"))
    {
        return false;
    }

    const auto guid = CopyGuid(static_cast<const SDK::ACrInfectionActor*>(actor)->GetGuid());
    return ReplayInfectionCatalog::FindIndex(guid[0], guid[1], guid[2], guid[3])
        != _targets.size();
}

/** Converts signed SDK GUID members to their exact unsigned word representation. */
std::array<std::uint32_t, 4> ReplayInfectionRegeneration::CopyGuid(const SDK::FGuid& guid)
{
    return {static_cast<std::uint32_t>(guid.A), static_cast<std::uint32_t>(guid.B),
        static_cast<std::uint32_t>(guid.C), static_cast<std::uint32_t>(guid.D)};
}

/** Logs a single batch-level admission failure without emitting per-target messages. */
bool ReplayInfectionRegeneration::Fail(const char* reason)
{
    ++_failures;
    LOG_WARN("Replay: FE1 infection preparation denied; reason=%s catalog=%llu resolved=%llu excluded=%llu",
        reason, static_cast<unsigned long long>(_targets.size()),
        static_cast<unsigned long long>(_resolved), static_cast<unsigned long long>(_excluded));
    return false;
}
}
#endif
