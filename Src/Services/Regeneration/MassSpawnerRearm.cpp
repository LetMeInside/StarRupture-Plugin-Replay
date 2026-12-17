/**
 * Rearms one authored Mass spawner using native Mass ownership state.
 * It reads the live persistent registry and removes only the matching executed GUID.
 */
#include "MassSpawnerRearm.h"
#include "Native/NativeApi.h"

#include <algorithm>
#include <cwchar>
#include <type_traits>

#include "plugin.h"
#include "plugin_helpers.h"

#pragma push_macro("min")
#pragma push_macro("max")
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#include "AuActorPlacement_classes.hpp"
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))

namespace Replay
{
    /** Retains the ModLoader identity used to resolve the current native bindings. */
    MassSpawnerRearm::MassSpawnerRearm(IPluginSelf* self, const MassSpawnerRearmTarget& target)
        : _target(target), _self(self)
    {
    }

    /** Captures the live Target registration and executed-set states without mutation. */
    bool MassSpawnerRearm::Prepare(SDK::UWorld* world)
    {
        _prepared = false;
        if (_self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
            || _self->hooks->Engine->IsGameThread == nullptr || !_self->hooks->Engine->IsGameThread()
            || world == nullptr)
        {
            return Fail("supported authoritative world or game thread is unavailable");
        }

        _world = world;
        _saveSubsystem = NativeApi::Functions().GetMassSaveSubsystem(world);
        if (_saveSubsystem == nullptr)
        {
            return Fail("world Mass save subsystem is unavailable");
        }

        _entityRegistrations = reinterpret_cast<std::uint8_t*>(_saveSubsystem)
            + NativeApi::Functions().MassEntities.Offset;
        _executedSpawnerGuids = reinterpret_cast<std::uint8_t*>(_saveSubsystem)
            + NativeApi::Functions().ExecutedSpawnerGuids.Offset;
        if (!ReadExecutedSnapshot(&_executedSnapshot, &_targetExecuted,
                &_preservedGuidExecuted, &_executedNativeCount)
            || !ReadTargetEntityRecords(&_targetEntityRecordCount, &_entityRegistryCount)
            || !ReadResidentTargetSpawners(&_residentTargetSpawnerCount))
        {
            return Fail("native executed, entity-registration, or resident-spawner snapshot failed");
        }

        return ValidateAdmissionState();
    }

    /** Revalidates the world-thread context and all borrowed owner pointers. */
    bool MassSpawnerRearm::ValidateContext(SDK::UWorld* world) const
    {
        if (!_prepared || world == nullptr || world != _world || _saveSubsystem == nullptr
            || _entityRegistrations == nullptr || _executedSpawnerGuids == nullptr
            || _self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
            || _self->hooks->Engine->IsGameThread == nullptr || !_self->hooks->Engine->IsGameThread())
        {
            return false;
        }

        return NativeApi::Functions().GetMassSaveSubsystem(world) == _saveSubsystem
            && reinterpret_cast<std::uint8_t*>(_saveSubsystem) + NativeApi::Functions().MassEntities.Offset
                == _entityRegistrations
            && reinterpret_cast<std::uint8_t*>(_saveSubsystem)
                + NativeApi::Functions().ExecutedSpawnerGuids.Offset
                == _executedSpawnerGuids;
    }

    /** Reads and sorts every authoritative executed GUID while identifying the two FE keys. */
    bool MassSpawnerRearm::ReadExecutedSnapshot(
        std::vector<GuidWords>* guids, bool* targetExecuted, bool* preservedGuidExecuted,
        std::int32_t* nativeCount) const
    {
        if (guids == nullptr || targetExecuted == nullptr || preservedGuidExecuted == nullptr
            || nativeCount == nullptr || _executedSpawnerGuids == nullptr)
        {
            return false;
        }

        const auto* set = static_cast<const SDK::TSet<SDK::FGuid>*>(_executedSpawnerGuids);
        *nativeCount = set->Num();
        if (!set->IsValid() || *nativeCount < 0 || set->Max() < *nativeCount
            || set->NumAllocated() < *nativeCount)
        {
            return false;
        }

        guids->clear();
        *targetExecuted = false;
        *preservedGuidExecuted = false;
        for (const SDK::FGuid& guid : *set)
        {
            const GuidWords words = ToWords(guid);
            guids->push_back(words);
            *targetExecuted = *targetExecuted || words == _target.SpawnerGuid;
            *preservedGuidExecuted = *preservedGuidExecuted || words == _target.PreservedGuid;
        }

        std::sort(guids->begin(), guids->end());
        return guids->size() == static_cast<std::size_t>(*nativeCount);
    }

    /** Counts exact Mass spawner config records in the live ID-to-spawn-data registry. */
    bool MassSpawnerRearm::ReadTargetEntityRecords(
        std::size_t* recordCount, std::int32_t* nativeCount) const
    {
        using EntityRegistry = SDK::TMap<SDK::FCrMassPersistentEntityID, SDK::FCrEntitySpawnData>;
        if (recordCount == nullptr || nativeCount == nullptr || _entityRegistrations == nullptr)
        {
            return false;
        }

        const auto* registry = static_cast<const EntityRegistry*>(_entityRegistrations);
        *nativeCount = registry->Num();
        *recordCount = 0;
        if (!registry->IsValid() || *nativeCount < 0 || registry->Max() < *nativeCount
            || registry->NumAllocated() < *nativeCount)
        {
            return false;
        }

        std::int32_t visitedCount = 0;
        for (const auto& entry : *registry)
        {
            if (visitedCount >= *nativeCount)
            {
                return false;
            }

            ++visitedCount;
            const auto& path = REPLAY_MAPPED_VALUE(EntityConfigDataPath, &entry.Value(),
                decltype(SDK::FCrEntitySpawnData::EntityConfigDataPath));
            if (path.CStr() == nullptr || path.Num() <= 0)
            {
                return false;
            }
            *recordCount += MatchesConfigPath(path.CStr());
        }

        return visitedCount == *nativeCount && *recordCount <= 1;
    }

    /** Detects the exact authored Target spawner in levels resident in the supplied world. */
    bool MassSpawnerRearm::ReadResidentTargetSpawners(
        std::size_t* residentCount) const
    {
        if (residentCount == nullptr || _world == nullptr || (*NativeApi::Functions().Mapped.WorldLevels.In(_world)).Num() <= 0)
        {
            return false;
        }

        *residentCount = 0;
        for (SDK::ULevel* level : (*NativeApi::Functions().Mapped.WorldLevels.In(_world)))
        {
            if (level == nullptr || (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) != _world)
            {
                return false;
            }
            const auto* actors = NativeApi::Functions().LevelActorsField.In(level);
            if (actors == nullptr)
            {
                return false;
            }
            for (SDK::AActor* actor : *actors)
            {
                if (actor == nullptr || actor->Class == nullptr
                    || !IsSpawnerClass(actor->Class))
                {
                    continue;
                }
                const auto* spawner = static_cast<const SDK::AAuAPSimpleMassSpawner*>(actor);
                *residentCount += MatchesSpawnerGuid(REPLAY_MAPPED_VALUE(SimpleSpawnerGuid,
                    spawner, decltype(SDK::AAuAPSimpleMassSpawner::Guid)));
            }
        }

        return *residentCount <= 1;
    }

    /** Checks whether the resident actor's reflected class chain is the exact native spawner base. */
    bool MassSpawnerRearm::IsSpawnerClass(const SDK::UStruct* actorClass) const
    {
        for (const SDK::UStruct* currentClass = actorClass; currentClass != nullptr;
            currentClass = currentClass->SuperStruct)
        {
            if (currentClass->GetName() == _target.NativeSpawnerClass)
            {
                return true;
            }
        }
        return false;
    }

    /** Validates the four executed/entity/residency states before allowing a reset commit. */
    bool MassSpawnerRearm::ValidateAdmissionState()
    {
        const bool targetEntityPresent = _targetEntityRecordCount == 1;
        const bool requiresRearm = _targetExecuted && !targetEntityPresent;
        if (!_targetExecuted && targetEntityPresent)
        {
            return Fail("Target entity registration exists without its authored executed-spawner key");
        }
        if (requiresRearm && _residentTargetSpawnerCount != 0)
        {
            return Fail("Target spawner is resident after its executed gate suppressed creation");
        }

        _prepared = true;
        LOG_INFO("Replay: Mass spawner reset preflight GUID = %08X-%08X-%08X-%08X, executed = %s, entityRecords = %llu, residentAuthoredSpawners = %llu, action = %s, observedGuidPreserved = %s, executedCount = %d, entityRegistryCount = %d",
            _target.SpawnerGuid[0], _target.SpawnerGuid[1], _target.SpawnerGuid[2], _target.SpawnerGuid[3],
            _targetExecuted ? "yes" : "no",
            static_cast<unsigned long long>(_targetEntityRecordCount),
            static_cast<unsigned long long>(_residentTargetSpawnerCount),
            requiresRearm ? "remove target guid" : "preserve native state",
            _preservedGuidExecuted ? "yes" : "no", _executedNativeCount, _entityRegistryCount);
        return true;
    }

    /** Removes only the authored Target GUID and verifies every unrelated key remains. */
    bool MassSpawnerRearm::Commit(SDK::UWorld* world)
    {
        if (!ValidateContext(world))
        {
            _prepared = false;
            return Fail("world or borrowed native save-owner state changed before commit");
        }

        if (!VerifyPreparedSnapshot())
        {
            _prepared = false;
            return Fail("native Target admission snapshot changed before coordinated commit");
        }

        const bool targetEntityPresent = _targetEntityRecordCount == 1;
        if (_targetExecuted && !targetEntityPresent)
        {
            if (_residentTargetSpawnerCount != 0)
            {
                _prepared = false;
                return Fail("Target spawner cannot be rearmed while resident or native removal is unavailable");
            }
            if (RemoveTargetExecutedGuid() != 1)
            {
                _prepared = false;
                return Fail("native TSet removal did not remove exactly the Mass spawner GUID");
            }
        }

        const bool postconditionVerified = VerifyPostCommit();
        _prepared = false;
        return postconditionVerified;
    }

    /** Verifies every authoritative native state value still matches preflight. */
    bool MassSpawnerRearm::VerifyPreparedSnapshot() const
    {
        std::vector<GuidWords> currentGuids;
        bool targetExecuted = false;
        bool preservedGuidExecuted = false;
        std::int32_t executedCount = 0;
        std::size_t targetEntityRecords = 0;
        std::int32_t registryCount = 0;
        std::size_t residentSpawners = 0;
        return ReadExecutedSnapshot(&currentGuids, &targetExecuted, &preservedGuidExecuted,
                &executedCount)
            && ReadTargetEntityRecords(&targetEntityRecords, &registryCount)
            && ReadResidentTargetSpawners(&residentSpawners)
            && currentGuids == _executedSnapshot && targetExecuted == _targetExecuted
            && preservedGuidExecuted == _preservedGuidExecuted
            && executedCount == _executedNativeCount && registryCount == _entityRegistryCount
            && targetEntityRecords == _targetEntityRecordCount
            && residentSpawners == _residentTargetSpawnerCount;
    }

    /** Calls the matched native TSet specialization with the engine-owned set and exact FE GUID. */
    std::int32_t MassSpawnerRearm::RemoveTargetExecutedGuid() const
    {
        const SDK::FGuid guid = TargetSpawnerGuid();
        return NativeApi::Functions().RemoveExecutedGuid(
            _executedSpawnerGuids, guid);
    }

    /** Verifies target removal, all unrelated set keys, entity absence, and Entry Terminal preservation. */
    bool MassSpawnerRearm::VerifyPostCommit() const
    {
        std::vector<GuidWords> after;
        bool targetExecutedAfter = false;
        bool preservedGuidExecutedAfter = false;
        std::int32_t executedCountAfter = 0;
        std::size_t targetEntityRecordsAfter = 0;
        std::int32_t registryCountAfter = 0;
        std::size_t residentSpawnersAfter = 0;
        if (!ReadExecutedSnapshot(&after, &targetExecutedAfter, &preservedGuidExecutedAfter,
                &executedCountAfter)
            || !ReadTargetEntityRecords(&targetEntityRecordsAfter, &registryCountAfter)
            || !ReadResidentTargetSpawners(&residentSpawnersAfter))
        {
            return Fail("native postcondition snapshot could not be read");
        }

        std::vector<GuidWords> expected = _executedSnapshot;
        if (_targetExecuted && _targetEntityRecordCount == 0)
        {
            std::erase(expected, _target.SpawnerGuid);
        }
        const bool verified = after == expected
            && targetExecutedAfter == (_targetExecuted && _targetEntityRecordCount == 1)
            && preservedGuidExecutedAfter == _preservedGuidExecuted
            && executedCountAfter == static_cast<std::int32_t>(expected.size())
            && registryCountAfter == _entityRegistryCount
            && targetEntityRecordsAfter == _targetEntityRecordCount
            && residentSpawnersAfter == _residentTargetSpawnerCount;
        LOG_INFO("Replay: Mass spawner native rearm postcondition verified = %s, targetGuidPresent = %s, observedGuidPreserved = %s, unrelatedExecutedKeysPreserved = %s, executedCount = %d->%d, entityRecords = %llu, residentSpawners = %llu",
            verified ? "yes" : "no", targetExecutedAfter ? "yes" : "no",
            preservedGuidExecutedAfter == _preservedGuidExecuted ? "yes" : "no",
            verified ? "yes" : "no", _executedNativeCount, executedCountAfter,
            static_cast<unsigned long long>(targetEntityRecordsAfter),
            static_cast<unsigned long long>(residentSpawnersAfter));
        return verified || Fail("native Target rearm postcondition differs from the prepared snapshot");
    }

    /** Returns whether the serialized config path names the exact authored device config. */
    bool MassSpawnerRearm::MatchesConfigPath(const wchar_t* path) const
    {
        return path != nullptr && std::wcscmp(path, _target.EntityConfigPath) == 0;
    }

    /** Compares one native FGuid with the exact authored spawner identity. */
    bool MassSpawnerRearm::MatchesSpawnerGuid(const SDK::FGuid& guid) const
    {
        return ToWords(guid) == _target.SpawnerGuid;
    }

    /** Compares a native GUID to a captured four-word identity. */
    MassSpawnerRearm::GuidWords
    MassSpawnerRearm::ToWords(const SDK::FGuid& guid)
    {
        return {static_cast<std::uint32_t>(guid.A), static_cast<std::uint32_t>(guid.B),
            static_cast<std::uint32_t>(guid.C), static_cast<std::uint32_t>(guid.D)};
    }

    /** Creates the exact authored spawner GUID without a global object lookup. */
    SDK::FGuid MassSpawnerRearm::TargetSpawnerGuid() const
    {
        SDK::FGuid guid{};
        guid.A = static_cast<std::int32_t>(_target.SpawnerGuid[0]);
        guid.B = static_cast<std::int32_t>(_target.SpawnerGuid[1]);
        guid.C = static_cast<std::int32_t>(_target.SpawnerGuid[2]);
        guid.D = static_cast<std::int32_t>(_target.SpawnerGuid[3]);
        return guid;
    }

    /** Stops the coordinated reset and records the exact failed admission or mutation stage. */
    bool MassSpawnerRearm::Fail(const char* reason) const
    {
        LOG_WARN("Replay: Mass spawner spawner regeneration denied, reason = %s", reason);
        return false;
    }
}
