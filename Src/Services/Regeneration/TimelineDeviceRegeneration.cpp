/**
 * Removes a selected timeline save record and preserves unrelated native records.
 * The native device initializes its own state when it next streams in.
 */
#include "TimelineDeviceRegeneration.h"
#include "Native/NativeApi.h"

#include <algorithm>
#include <cstring>
#include <cstddef>
#include <utility>

#include "plugin.h"

#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<const Type*>(NativeApi::Functions().Mapped.Field.In(Object)))

namespace Replay
{

    /** Retains the ModLoader property service needed for reflected native map access. */
    TimelineDeviceRegeneration::TimelineDeviceRegeneration(IPluginSelf* self,
        std::array<std::uint32_t, 4> targetGuid)
        : _targetGuid(targetGuid), _self(self)
    {
    }

    /** Validates and snapshots the exact map entry before any reset component commits. */
    bool TimelineDeviceRegeneration::Prepare(SDK::ACrGameStateBase* gameState)
    {
        if (_self == nullptr || _self->hooks == nullptr || _self->hooks->ObjectProperties == nullptr
            || !_self->hooks->ObjectProperties->IsReady()
            || gameState == nullptr)
        {
            return false;
        }

        auto* properties = _self->hooks->ObjectProperties;
        _property = properties->FindPropertyOnObject(gameState, "MegamachineTimelineDevices");
        if (_property == nullptr || properties->GetPropertyArrayDim(_property) != 1
            || properties->GetPropertySize(_property)
            != sizeof(SDK::TMap<SDK::FGuid, SDK::FMegamachineTimelineDeviceSaveData>))
        {
            return false;
        }

        auto* reflectedProperty = static_cast<SDK::FProperty*>(_property);
        if (reflectedProperty->ClassPrivate == nullptr
            || (reflectedProperty->ClassPrivate->CastFlags
                & static_cast<std::uint64_t>(SDK::EClassCastFlags::MapProperty)) == 0)
        {
            return false;
        }

        std::int32_t targetIndex = -1;
        _gameState = gameState;
        _map = NativeApi::Functions().Mapped.MegamachineTimelineDevices.In(gameState);
        if (_map == nullptr || !ReadMapSnapshot(&_entryCount, &targetIndex, &_unrelatedGuids))
        {
            _gameState = nullptr;
            _map = nullptr;
            _property = nullptr;
            return false;
        }

        _targetPresent = targetIndex >= 0;
        _targetValueKnown = !_targetPresent
            || ReadTargetValue(targetIndex, &_targetState, &_targetTime,
                &_targetActivated);
        if (!_targetPresent || !_targetValueKnown)
        {
            return false;
        }
        _prepared = true;
        return true;
    }

    /** Confirms the live map still matches the prepared key and entry snapshot. */
    bool TimelineDeviceRegeneration::ValidatePreparedState() const
    {
        if (!_prepared || _gameState == nullptr || _property == nullptr || _map == nullptr
            || _self == nullptr || _self->hooks == nullptr || _self->hooks->ObjectProperties == nullptr)
        {
            return false;
        }

        auto* properties = _self->hooks->ObjectProperties;
        if (properties->GetPropertyRawPtr(_gameState, _property) != _map)
        {
            return false;
        }

        std::size_t entryCount = 0;
        std::int32_t targetIndex = -1;
        std::vector<GuidWords> unrelatedGuids;
        return ReadMapSnapshot(&entryCount, &targetIndex, &unrelatedGuids)
            && entryCount == _entryCount
            && (targetIndex >= 0) == _targetPresent
            && _targetValueKnown
            && TargetValueMatches(targetIndex)
            && unrelatedGuids == _unrelatedGuids;
    }

    /** Re-snapshots unrelated map keys after another prepared target is removed. */
    bool TimelineDeviceRegeneration::RefreshAfterMapMutation(
        SDK::ACrGameStateBase* gameState,
        const std::array<std::uint32_t, 4>& removedGuid)
    {
        if (!_prepared || gameState != _gameState || _property == nullptr
            || _self == nullptr || _self->hooks == nullptr
            || _self->hooks->ObjectProperties == nullptr
            || _self->hooks->ObjectProperties->GetPropertyRawPtr(gameState, _property)
                != _map)
        {
            return false;
        }

        std::size_t entryCount = 0;
        std::int32_t targetIndex = -1;
        std::vector<GuidWords> unrelatedGuids;
        std::vector<GuidWords> expectedUnrelated = _unrelatedGuids;
        const auto removedEntry = std::find(expectedUnrelated.begin(),
            expectedUnrelated.end(), removedGuid);
        if (removedEntry == expectedUnrelated.end())
        {
            return false;
        }
        expectedUnrelated.erase(removedEntry);
        if (!ReadMapSnapshot(&entryCount, &targetIndex, &unrelatedGuids)
            || entryCount + 1 != _entryCount
            || (targetIndex >= 0) != _targetPresent
            || !TargetValueMatches(targetIndex)
            || unrelatedGuids != expectedUnrelated)
        {
            return false;
        }

        _entryCount = entryCount;
        _unrelatedGuids = std::move(unrelatedGuids);
        return true;
    }

    /** Confirms the prepared target key is absent after its commit. */
    bool TimelineDeviceRegeneration::VerifyTargetAbsent() const
    {
        if (!_prepared || !_targetPresent || _gameState == nullptr
            || _property == nullptr || _map == nullptr || _self == nullptr
            || _self->hooks == nullptr || _self->hooks->ObjectProperties == nullptr
            || _self->hooks->ObjectProperties->GetPropertyRawPtr(_gameState, _property)
                != _map)
        {
            return false;
        }

        std::size_t entryCount = 0;
        std::int32_t targetIndex = -1;
        std::vector<GuidWords> unrelatedGuids;
        return ReadMapSnapshot(&entryCount, &targetIndex, &unrelatedGuids)
            && targetIndex < 0;
    }

    /** Confirms the committed map retains exactly its prepared unrelated entries. */
    bool TimelineDeviceRegeneration::VerifyUnrelatedEntries() const
    {
        if (!_prepared || !_targetPresent || _gameState == nullptr
            || _property == nullptr || _map == nullptr || _self == nullptr
            || _self->hooks == nullptr || _self->hooks->ObjectProperties == nullptr
            || _self->hooks->ObjectProperties->GetPropertyRawPtr(_gameState, _property)
                != _map)
        {
            return false;
        }

        std::size_t entryCount = 0;
        std::int32_t targetIndex = -1;
        std::vector<GuidWords> unrelatedGuids;
        const std::size_t expectedEntryCount = _entryCount - 1;
        return ReadMapSnapshot(&entryCount, &targetIndex, &unrelatedGuids)
            && targetIndex < 0 && entryCount == expectedEntryCount
            && unrelatedGuids == _unrelatedGuids;
    }

    /** Removes only the target key and verifies unrelated keys remain present. */
    TimelineDeviceRegeneration::CommitResult TimelineDeviceRegeneration::Commit()
    {
        CommitResult result{};
        result.TargetWasPresent = _targetPresent;
        if (!_prepared || _gameState == nullptr || _property == nullptr || _map == nullptr
            || _self == nullptr || _self->hooks == nullptr || _self->hooks->ObjectProperties == nullptr
            || _self->hooks->ObjectProperties->GetPropertyRawPtr(_gameState, _property) != _map)
        {
            return result;
        }

        std::size_t entryCount = 0;
        std::int32_t targetIndex = -1;
        std::vector<GuidWords> unrelatedGuids;
        if (!ReadMapSnapshot(&entryCount, &targetIndex, &unrelatedGuids)
            || entryCount != _entryCount
            || (targetIndex >= 0) != _targetPresent
            || !TargetValueMatches(targetIndex)
            || unrelatedGuids != _unrelatedGuids)
        {
            return result;
        }

        result.EntriesBefore = entryCount;
        result.UnrelatedEntriesPreserved = _unrelatedGuids.size();
        if (_targetPresent)
        {
            auto* typedMap = static_cast<SDK::TMap<SDK::FGuid,
                SDK::FMegamachineTimelineDeviceSaveData>*>(_map);
            if (targetIndex < 0 || !typedMap->IsValidIndex(targetIndex)
                || !MatchesGuid((*typedMap)[targetIndex].Key(), _targetGuid)
                || !RemoveMapEntry(_property, _map, targetIndex))
            {
                return result;
            }

            result.RemovalAttempted = true;
        }

        entryCount = 0;
        targetIndex = -1;
        unrelatedGuids.clear();
        result.PostStateVerified = ReadMapSnapshot(&entryCount, &targetIndex, &unrelatedGuids);
        result.EntriesAfter = entryCount;
        result.RecordRemoved = result.RemovalAttempted && result.PostStateVerified && targetIndex < 0;
        result.Succeeded = result.PostStateVerified
            && targetIndex < 0
            && entryCount == _entryCount - (_targetPresent ? 1u : 0u)
            && unrelatedGuids == _unrelatedGuids;
        return result;
    }

    /** Reads the target's mapped native state, time, and activation values. */
    bool TimelineDeviceRegeneration::ReadTargetValue(std::int32_t internalIndex,
        std::uint8_t* state, float* time, bool* activated) const
    {
        auto* typedMap = static_cast<SDK::TMap<SDK::FGuid,
            SDK::FMegamachineTimelineDeviceSaveData>*>(_map);
        if (typedMap == nullptr || internalIndex < 0
            || !typedMap->IsValidIndex(internalIndex) || state == nullptr
            || time == nullptr || activated == nullptr)
        {
            return false;
        }

        const auto& record = (*typedMap)[internalIndex].Value();
        *state = static_cast<std::uint8_t>(REPLAY_MAPPED_VALUE(TimelineDeviceState,
            &record, decltype(SDK::FMegamachineTimelineDeviceSaveData::State)));
        *time = REPLAY_MAPPED_VALUE(TimelineDeviceTime, &record,
            decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime));
        *activated = REPLAY_MAPPED_VALUE(TimelineDeviceActivated, &record,
            decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated));
        return true;
    }

    /** Confirms that the exact target value still matches its preflight snapshot. */
    bool TimelineDeviceRegeneration::TargetValueMatches(std::int32_t internalIndex) const
    {
        if (!_targetPresent)
        {
            return internalIndex < 0;
        }

        std::uint8_t state = 0;
        float time = 0.0f;
        bool activated = false;
        return _targetValueKnown
            && ReadTargetValue(internalIndex, &state, &time, &activated)
            && state == _targetState && time == _targetTime
            && activated == _targetActivated;
    }

    /** Identifies the supplied target without calling SDK GetGuid wrappers. */
    bool TimelineDeviceRegeneration::MatchesGuid(const SDK::FGuid& guid,
        const std::array<std::uint32_t, 4>& words)
    {
        return static_cast<std::uint32_t>(guid.A) == words[0]
            && static_cast<std::uint32_t>(guid.B) == words[1]
            && static_cast<std::uint32_t>(guid.C) == words[2]
            && static_cast<std::uint32_t>(guid.D) == words[3];
    }

    /** Reads the reflected map and captures the target index and unrelated GUIDs. */
    bool TimelineDeviceRegeneration::ReadMapSnapshot(std::size_t* entryCount,
        std::int32_t* targetInternalIndex,
        std::vector<GuidWords>* unrelatedGuids) const
    {
        if (entryCount == nullptr || targetInternalIndex == nullptr || unrelatedGuids == nullptr
            || _property == nullptr || _map == nullptr || _self == nullptr || _self->hooks == nullptr
            || _self->hooks->ObjectProperties == nullptr)
        {
            return false;
        }

        auto* typedMap = static_cast<SDK::TMap<SDK::FGuid,
            SDK::FMegamachineTimelineDeviceSaveData>*>(_map);
        if (!typedMap->IsValid())
        {
            return false;
        }

        auto* mapProperty = static_cast<SDK::FMapProperty*>(_property);
        void* keyProperty = nullptr;
        void* valueProperty = nullptr;
        if (!ValidateMapProperties(mapProperty, &keyProperty, &valueProperty))
        {
            return false;
        }

        return ReadMapEntries(mapProperty, keyProperty, entryCount,
            targetInternalIndex, unrelatedGuids);
    }

    /** Walks map keys with their engine layout and snapshots all non-target GUIDs. */
    bool TimelineDeviceRegeneration::ReadMapEntries(void* mapProperty, void* keyProperty,
        std::size_t* entryCount, std::int32_t* targetInternalIndex,
        std::vector<GuidWords>* unrelatedGuids) const
    {
        if (mapProperty == nullptr || keyProperty == nullptr || entryCount == nullptr
            || targetInternalIndex == nullptr || unrelatedGuids == nullptr)
        {
            return false;
        }

        SDK::FGuid targetGuid{};
        targetGuid.A = static_cast<std::int32_t>(_targetGuid[0]);
        targetGuid.B = static_cast<std::int32_t>(_targetGuid[1]);
        targetGuid.C = static_cast<std::int32_t>(_targetGuid[2]);
        targetGuid.D = static_cast<std::int32_t>(_targetGuid[3]);
        auto* typedMap = static_cast<SDK::TMap<SDK::FGuid,
            SDK::FMegamachineTimelineDeviceSaveData>*>(_map);
        *entryCount = static_cast<std::size_t>(typedMap->Num());
        *targetInternalIndex = -1;
        unrelatedGuids->clear();
        for (std::int32_t internalIndex = 0; internalIndex < typedMap->Max(); ++internalIndex)
        {
            if (!typedMap->IsValidIndex(internalIndex))
            {
                continue;
            }

            const SDK::FGuid& key = (*typedMap)[internalIndex].Key();
            if (!ReadMapEntryKey(&key, targetGuid, internalIndex,
                targetInternalIndex, unrelatedGuids))
            {
                return false;
            }
        }

        std::sort(unrelatedGuids->begin(), unrelatedGuids->end());
        return unrelatedGuids->size() + (*targetInternalIndex >= 0 ? 1u : 0u) == *entryCount;
    }

    /** Records the target map slot or copies one unrelated native GUID key. */
    bool TimelineDeviceRegeneration::ReadMapEntryKey(const void* key,
        const SDK::FGuid& targetGuid, std::int32_t internalIndex,
        std::int32_t* targetInternalIndex, std::vector<GuidWords>* unrelatedGuids) const
    {
        const auto* guid = static_cast<const SDK::FGuid*>(key);
        if (guid->A == targetGuid.A && guid->B == targetGuid.B
            && guid->C == targetGuid.C && guid->D == targetGuid.D)
        {
            if (*targetInternalIndex >= 0)
            {
                return false;
            }

            *targetInternalIndex = internalIndex;
            return true;
        }

        unrelatedGuids->push_back(GuidWords{
            static_cast<std::uint32_t>(guid->A),
            static_cast<std::uint32_t>(guid->B),
            static_cast<std::uint32_t>(guid->C),
            static_cast<std::uint32_t>(guid->D) });
        return true;
    }

    /** Validates the reflected key/value types and returns their native properties. */
    bool TimelineDeviceRegeneration::ValidateMapProperties(void* mapProperty,
        void** keyProperty, void** valueProperty) const
    {
        if (mapProperty == nullptr || keyProperty == nullptr || valueProperty == nullptr
            || _self == nullptr || _self->hooks == nullptr || _self->hooks->ObjectProperties == nullptr)
        {
            return false;
        }

        auto* nativeMapProperty = static_cast<SDK::FMapProperty*>(mapProperty);
        SDK::FProperty* nativeKeyProperty = nativeMapProperty->KeyProperty;
        SDK::FProperty* nativeValueProperty = nativeMapProperty->ValueProperty;
        auto* properties = _self->hooks->ObjectProperties;
        if (nativeKeyProperty == nullptr || nativeValueProperty == nullptr
            || properties->GetPropertyArrayDim(nativeKeyProperty) != 1
            || properties->GetPropertyArrayDim(nativeValueProperty) != 1
            || properties->GetPropertySize(nativeKeyProperty) != sizeof(SDK::FGuid)
            || properties->GetPropertySize(nativeValueProperty)
                != sizeof(SDK::FMegamachineTimelineDeviceSaveData))
        {
            return false;
        }

        char keyStructName[128]{};
        char valueStructName[128]{};
        if (!properties->GetPropertyStructTypeName(nativeKeyProperty, keyStructName, sizeof(keyStructName))
            || !properties->GetPropertyStructTypeName(nativeValueProperty, valueStructName, sizeof(valueStructName))
            || std::strcmp(keyStructName, "Guid") != 0
            || std::strcmp(valueStructName, "MegamachineTimelineDeviceSaveData") != 0)
        {
            return false;
        }

        *keyProperty = nativeKeyProperty;
        *valueProperty = nativeValueProperty;
        return true;
    }


    /** Constructs Unreal's reflected helper and removes one validated sparse-map slot. */
    bool TimelineDeviceRegeneration::RemoveMapEntry(void* mapProperty, void* map,
        std::int32_t internalIndex)
    {
        if (mapProperty == nullptr || map == nullptr || internalIndex < 0)
        {
            return false;
        }

        alignas(16) std::byte helperStorage[128]{};
        auto constructHelper = NativeApi::Functions().ConstructMapHelper;
        auto removeAt = NativeApi::Functions().RemoveMapEntry;
        constructHelper(helperStorage, mapProperty, map);
        removeAt(helperStorage, internalIndex, 1);
        return true;
    }
}
