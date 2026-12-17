/**
 * Restores cyst and selected area-volume completion values in native GameState data.
 * Natural streaming and native volume logic continue to own actor behavior and door effects.
 */
#include "InfectionRegeneration.h"
#include "Native/NativeApi.h"
#include "Services/Facility/FacilityInspection.h"
#include "plugin_helpers.h"

#include <algorithm>
#include <type_traits>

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

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))

namespace Replay
{
/** Initializes the target identities and begins elapsed-time accounting. */
InfectionRegeneration::InfectionRegeneration(std::span<const InfectionPlacement> cysts,
    std::span<const InfectionAreaPlacement> controllers,
    std::span<const std::string_view> residentCells)
    : _targets(cysts.size()), _areaVolumeTargets(controllers.size()),
      _residentCells(residentCells), _started(std::chrono::steady_clock::now())
{
    for (std::size_t index = 0; index < _targets.size(); ++index)
    {
        _targets[index].Guid = cysts[index].Guid;
    }

    for (std::size_t index = 0; index < _areaVolumeTargets.size(); ++index)
    {
        _areaVolumeTargets[index].Guid =
            controllers[index].Guid;
    }
}

/** Emits separate cyst and selected controller counts without logging individual records. */
InfectionRegeneration::~InfectionRegeneration()
{
    const double elapsedMilliseconds = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - _started).count();
    LOG_INFO("Replay: infection batch cysts catalog = %llu, resolved = %llu, destroyed = %llu, alreadyIntact = %llu, absentIntact = %llu, restored = %llu area volumes, selected = %llu, resolved = %llu, destroyed = %llu, alreadyIntact = %llu, absentIntact = %llu, restored = %llu, nativeWrites = %llu, excluded = %llu, unrelatedRecords = %llu, unrelatedPreserved = %s, failures = %llu, elapsed = %.2fms",
        static_cast<unsigned long long>(_targets.size()),
        static_cast<unsigned long long>(_resolved),
        static_cast<unsigned long long>(_destroyed),
        static_cast<unsigned long long>(_alreadyIntact),
        static_cast<unsigned long long>(_absentIntact),
        static_cast<unsigned long long>(_restored),
        static_cast<unsigned long long>(_includeDoorProgressionVolumes
            ? _areaVolumeTargets.size() : 0),
        static_cast<unsigned long long>(_volumeResolved),
        static_cast<unsigned long long>(_volumeDestroyed),
        static_cast<unsigned long long>(_volumeAlreadyIntact),
        static_cast<unsigned long long>(_volumeAbsentIntact),
        static_cast<unsigned long long>(_volumeRestored),
        static_cast<unsigned long long>(_nativeWrites),
        static_cast<unsigned long long>(_excluded),
        static_cast<unsigned long long>(_recordsBefore - _targetRecords
            - (_includeDoorProgressionVolumes ? _volumeRecords : 0)),
        _unrelatedPreserved ? "yes" : "not verified",
        static_cast<unsigned long long>(_failures), elapsedMilliseconds);
}

/** Validates residency and snapshots all infection keys before any reset component commits. */
bool InfectionRegeneration::Prepare(SDK::UWorld* world,
    bool includeDoorProgressionVolumes)
{
    if (world == nullptr || (*NativeApi::Functions().Mapped.WorldGameState.In(world)) == nullptr)
    {
        return Fail("world or GameState is unavailable");
    }

    _world = world;
    _gameState = static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    _includeDoorProgressionVolumes = includeDoorProgressionVolumes;
    std::size_t residentTargets = 0;
    if (!ConfirmNoResidentTargets(world, &residentTargets))
    {
        _excluded = residentTargets;
        return Fail("one or more selected cyst/controller actors are resident or residency could not be inspected");
    }

    if (!CaptureRecords(_gameState))
    {
        return Fail("native infection save map is invalid or contains duplicate catalog keys");
    }

    _prepared = true;
    return true;
}

/** Confirms the admitted world and complete infection map are unchanged before commit. */
bool InfectionRegeneration::ValidatePreparedState() const
{
    std::size_t residentTargets = 0;
    return _prepared && _world != nullptr && (*NativeApi::Functions().Mapped.WorldGameState.In(_world)) == _gameState
        && ConfirmNoResidentTargets(_world, &residentTargets)
        && MatchesPreparedRecords(_gameState, false);
}

/** Applies native false-state updates only to destroyed records already present in the selected catalogs. */
InfectionRegeneration::CommitResult InfectionRegeneration::Commit()
{
    CommitResult result{};
    if (!_prepared || _world == nullptr || _gameState == nullptr
        || (*NativeApi::Functions().Mapped.WorldGameState.In(_world)) != _gameState)
    {
        ++_failures;
        LOG_ERROR("Replay: infection commit skipped because its prepared world or save map changed");
        return result;
    }

    ResetDestroyedTargets(_targets.data(), _targets.size());
    if (_includeDoorProgressionVolumes)
    {
        ResetDestroyedTargets(_areaVolumeTargets.data(), _areaVolumeTargets.size());
    }

    _restored = CountRestoredRecords();
    _volumeRestored = CountRestoredAreaVolumeRecords();
    _unrelatedPreserved = MatchesPreparedRecords(_gameState, true);
    if (!_unrelatedPreserved)
    {
        ++_failures;
        LOG_ERROR("Replay: native infection commit verification failed, cystRecordsRestored = %llu, areaVolumeRecordsRestored = %llu, nativeWrites = %llu",
            static_cast<unsigned long long>(_restored),
            static_cast<unsigned long long>(_volumeRestored),
            static_cast<unsigned long long>(_nativeWrites));
    }

    result.Succeeded = _unrelatedPreserved;
    result.RestoredRecords = _restored;
    result.RestoredAreaVolumeRecords = _volumeRestored;
    result.NativeWrites = _nativeWrites;
    return result;
}

/** Copies native records and associates each known GUID without changing the map. */
bool InfectionRegeneration::CaptureRecords(SDK::ACrGameStateBase* gameState)
{
    auto& infectionRecords = REPLAY_MAPPED_VALUE(InfectionActors, gameState,
        decltype(SDK::ACrGameStateBase::InfectionActors));
    if (!infectionRecords.IsValid())
    {
        return false;
    }

    _records.clear();
    _records.reserve(infectionRecords.Num());
    _recordsBefore = static_cast<std::size_t>(infectionRecords.Num());
    ResetCapturedTargets();

    for (const auto& entry : infectionRecords)
    {
        if (!AssociateRecord(entry.Key(), entry.Value()))
        {
            return false;
        }
    }

    std::sort(_records.begin(), _records.end(),
        [](const RecordSnapshot& left, const RecordSnapshot& right)
        {
            return left.Guid < right.Guid;
        });
    CountCapturedTargets();
    return true;
}

/** Clears target map flags before associating the current native snapshot. */
void InfectionRegeneration::ResetCapturedTargets()
{
    _targetRecords = 0;
    _volumeRecords = 0;
    for (Target& target : _targets)
    {
        target.HasRecord = false;
        target.WasDestroyed = false;
    }

    for (Target& target : _areaVolumeTargets)
    {
        target.HasRecord = false;
        target.WasDestroyed = false;
    }
}

/** Records one saved value and associates it only with an enabled exact GUID target. */
bool InfectionRegeneration::AssociateRecord(const SDK::FGuid& nativeGuid,
    const SDK::FInfectionActorSaveData& saveData)
{
    const auto guid = CopyGuid(nativeGuid);
    const bool wasDestroyed = REPLAY_MAPPED_VALUE(InfectionDestroyed, &saveData,
        decltype(SDK::FInfectionActorSaveData::bWasDestroyed));
    _records.push_back({guid, wasDestroyed});
    bool isAreaVolume = false;
    const std::size_t targetIndex = FindTargetIndex(guid, &isAreaVolume);
    if (targetIndex == (isAreaVolume ? _areaVolumeTargets.size() : _targets.size()))
    {
        return true;
    }

    Target* target = GetTarget(targetIndex, isAreaVolume);
    if (target == nullptr || target->HasRecord)
    {
        return false;
    }

    target->HasRecord = true;
    target->WasDestroyed = wasDestroyed;
    if (isAreaVolume)
    {
        ++_volumeRecords;
    }
    else
    {
        ++_targetRecords;
    }

    return true;
}

/** Summarizes one preflight state for each authored placement. */
void InfectionRegeneration::CountCapturedTargets()
{
    _resolved = _targets.size();
    _volumeResolved = _includeDoorProgressionVolumes ? _areaVolumeTargets.size() : 0;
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

    for (const Target& target : _areaVolumeTargets)
    {
        if (!_includeDoorProgressionVolumes)
        {
            continue;
        }

        if (!target.HasRecord)
        {
            ++_volumeAbsentIntact;
        }
        else if (target.WasDestroyed)
        {
            ++_volumeDestroyed;
        }
        else
        {
            ++_volumeAlreadyIntact;
        }
    }
}

/** Rejects an admitted reset if a selected cyst or volume remains resident in loaded levels. */
bool InfectionRegeneration::ConfirmNoResidentTargets(SDK::UWorld* world,
    std::size_t* residentTargets) const
{
    if (world == nullptr || residentTargets == nullptr || (*NativeApi::Functions().Mapped.WorldLevels.In(world)).Num() == 0)
    {
        return false;
    }

    *residentTargets = 0;
    for (SDK::ULevel* level : (*NativeApi::Functions().Mapped.WorldLevels.In(world)))
    {
        if (level == nullptr || (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) != world)
        {
            return false;
        }

        std::string packageName;
        if (!FacilityInspection::GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        if (std::find(_residentCells.begin(), _residentCells.end(), packageName) == _residentCells.end())
        {
            continue;
        }

        const auto* actors = NativeApi::Functions().LevelActorsField.In(level);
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

            if (IsResidentTargetActor(actor))
            {
                ++*residentTargets;
            }
        }
    }

    return *residentTargets == 0;
}

/** Checks every saved key and value against the preflight snapshot or the committed target state. */
bool InfectionRegeneration::MatchesPreparedRecords(
    SDK::ACrGameStateBase* gameState, bool afterCommit) const
{
    const auto& infectionRecords = REPLAY_MAPPED_VALUE(InfectionActors, gameState,
        decltype(SDK::ACrGameStateBase::InfectionActors));
    if (!infectionRecords.IsValid()
        || static_cast<std::size_t>(infectionRecords.Num()) != _recordsBefore)
    {
        return false;
    }

    for (const auto& entry : infectionRecords)
    {
        const auto guid = CopyGuid(entry.Key());
        const bool wasDestroyed = REPLAY_MAPPED_VALUE(InfectionDestroyed, &entry.Value(),
            decltype(SDK::FInfectionActorSaveData::bWasDestroyed));
        bool expectedWasDestroyed = false;
        if (!FindExpectedRecord(guid, afterCommit, &expectedWasDestroyed)
            || wasDestroyed != expectedWasDestroyed)
        {
            return false;
        }
    }

    return true;
}

/** Counts restored cyst records whose true destruction bit was cleared during commit. */
std::size_t InfectionRegeneration::CountRestoredRecords() const
{
    if (_gameState == nullptr || !REPLAY_MAPPED_VALUE(InfectionActors, _gameState,
        decltype(SDK::ACrGameStateBase::InfectionActors)).IsValid())
    {
        return 0;
    }

    std::size_t restoredRecords = 0;
    for (const auto& entry : REPLAY_MAPPED_VALUE(InfectionActors, _gameState,
        decltype(SDK::ACrGameStateBase::InfectionActors)))
    {
        const auto guid = CopyGuid(entry.Key());
        const std::size_t targetIndex = FindIndex(_targets, guid);
        if (targetIndex != _targets.size() && _targets[targetIndex].WasDestroyed
            && !REPLAY_MAPPED_VALUE(InfectionDestroyed, &entry.Value(),
                decltype(SDK::FInfectionActorSaveData::bWasDestroyed)))
        {
            ++restoredRecords;
        }
    }

    return restoredRecords;
}

/** Counts restored area-volume records whose true completion bit was cleared during commit. */
std::size_t InfectionRegeneration::CountRestoredAreaVolumeRecords() const
{
    if (!_includeDoorProgressionVolumes || _gameState == nullptr
        || !REPLAY_MAPPED_VALUE(InfectionActors, _gameState,
            decltype(SDK::ACrGameStateBase::InfectionActors)).IsValid())
    {
        return 0;
    }

    std::size_t restoredRecords = 0;
    for (const auto& entry : REPLAY_MAPPED_VALUE(InfectionActors, _gameState,
        decltype(SDK::ACrGameStateBase::InfectionActors)))
    {
        const auto guid = CopyGuid(entry.Key());
        const std::size_t targetIndex = FindIndex(_areaVolumeTargets, guid);
        if (targetIndex != _areaVolumeTargets.size()
            && _areaVolumeTargets[targetIndex].WasDestroyed
            && !REPLAY_MAPPED_VALUE(InfectionDestroyed, &entry.Value(),
                decltype(SDK::FInfectionActorSaveData::bWasDestroyed)))
        {
            ++restoredRecords;
        }
    }

    return restoredRecords;
}

/** Applies the existing native writer to destroyed records already present in one catalog. */
void InfectionRegeneration::ResetDestroyedTargets(Target* targets,
    std::size_t targetCount)
{
    for (std::size_t index = 0; index < targetCount; ++index)
    {
        const Target& target = targets[index];
        if (!target.HasRecord || !target.WasDestroyed)
        {
            continue;
        }

        SDK::FInfectionActorSaveData intactState{};
        REPLAY_MAPPED_VALUE(InfectionDestroyed, &intactState,
            decltype(SDK::FInfectionActorSaveData::bWasDestroyed)) = false;
        NativeApi::Functions().SaveInfectionActorRawData(_gameState,
            SDK::FGuid{static_cast<int32_t>(target.Guid[0]), static_cast<int32_t>(target.Guid[1]),
                static_cast<int32_t>(target.Guid[2]), static_cast<int32_t>(target.Guid[3])},
            intactState);
        ++_nativeWrites;
    }
}

/** Finds the snapshotted value, applying the intended false value after commit to reset targets. */
bool InfectionRegeneration::FindExpectedRecord(
    const std::array<std::uint32_t, 4>& guid, bool afterCommit,
    bool* expectedWasDestroyed) const
{
    bool isAreaVolume = false;
    const std::size_t targetIndex = FindTargetIndex(guid, &isAreaVolume);
    const std::size_t targetCount = isAreaVolume
        ? _areaVolumeTargets.size() : _targets.size();
    const Target* target = targetIndex == targetCount
        ? nullptr : GetTarget(targetIndex, isAreaVolume);
    if (target != nullptr && afterCommit && target->WasDestroyed)
    {
        *expectedWasDestroyed = false;
        return true;
    }

    const auto record = std::lower_bound(_records.begin(), _records.end(), guid,
        [](const RecordSnapshot& candidate, const std::array<std::uint32_t, 4>& key)
        {
            return candidate.Guid < key;
        });
    if (record != _records.end() && record->Guid == guid)
    {
        *expectedWasDestroyed = record->WasDestroyed;
        return true;
    }

    return false;
}

std::size_t InfectionRegeneration::FindIndex(std::span<const Target> targets,
    const std::array<std::uint32_t, 4>& guid)
{
    const auto match = std::find_if(targets.begin(), targets.end(),
        [&guid](const Target& target) { return target.Guid == guid; });
    return static_cast<std::size_t>(match - targets.begin());
}

/** Resolves one GUID across the cyst and enabled door-controller catalogs. */
std::size_t InfectionRegeneration::FindTargetIndex(
    const std::array<std::uint32_t, 4>& guid, bool* isAreaVolume) const
{
    const std::size_t cystIndex = FindIndex(_targets, guid);
    if (cystIndex != _targets.size())
    {
        *isAreaVolume = false;
        return cystIndex;
    }

    if (!_includeDoorProgressionVolumes)
    {
        *isAreaVolume = false;
        return _targets.size();
    }

    const std::size_t volumeIndex = FindIndex(_areaVolumeTargets, guid);
    if (volumeIndex != _areaVolumeTargets.size())
    {
        *isAreaVolume = true;
        return volumeIndex;
    }

    *isAreaVolume = false;
    return _targets.size();
}

/** Returns the immutable target from the selected infection-record catalog. */
const InfectionRegeneration::Target* InfectionRegeneration::GetTarget(
    std::size_t targetIndex, bool isAreaVolume) const
{
    if (isAreaVolume)
    {
        return targetIndex < _areaVolumeTargets.size()
            ? &_areaVolumeTargets[targetIndex] : nullptr;
    }

    return targetIndex < _targets.size() ? &_targets[targetIndex] : nullptr;
}

/** Returns the mutable target from the selected infection-record catalog. */
InfectionRegeneration::Target* InfectionRegeneration::GetTarget(
    std::size_t targetIndex, bool isAreaVolume)
{
    if (isAreaVolume)
    {
        return targetIndex < _areaVolumeTargets.size()
            ? &_areaVolumeTargets[targetIndex] : nullptr;
    }

    return targetIndex < _targets.size() ? &_targets[targetIndex] : nullptr;
}

/** Compares a resident native actor's authored GUID with the validated catalog. */
bool InfectionRegeneration::IsResidentTargetActor(const SDK::AActor* actor) const
{
    if (FacilityInspection::IsActorClass(actor, "CrInfectionActor"))
    {
        const auto guid = CopyGuid(static_cast<const SDK::ACrInfectionActor*>(actor)->GetGuid());
        return FindIndex(_targets, guid)
            != _targets.size();
    }

    if (!_includeDoorProgressionVolumes
        || !FacilityInspection::IsActorClass(actor, "CrInfectionAreaVolume"))
    {
        return false;
    }

    const auto guid = CopyGuid(
        static_cast<const SDK::ACrInfectionAreaVolume*>(actor)->GetGuid());
    return FindIndex(_areaVolumeTargets, guid)
        != _areaVolumeTargets.size();
}

/** Converts signed SDK GUID members to their exact unsigned word representation. */
std::array<std::uint32_t, 4> InfectionRegeneration::CopyGuid(const SDK::FGuid& guid)
{
    return {static_cast<std::uint32_t>(guid.A), static_cast<std::uint32_t>(guid.B),
        static_cast<std::uint32_t>(guid.C), static_cast<std::uint32_t>(guid.D)};
}

/** Logs a single batch-level admission failure without emitting per-target messages. */
bool InfectionRegeneration::Fail(const char* reason)
{
    ++_failures;
    LOG_WARN("Replay: infection preparation denied, reason = %s, catalog = %llu, resolved = %llu, excluded = %llu",
        reason, static_cast<unsigned long long>(_targets.size()),
        static_cast<unsigned long long>(_resolved), static_cast<unsigned long long>(_excluded));
    return false;
}
}
