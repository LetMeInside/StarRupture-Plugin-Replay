/**
 * Restores verified door records through native removal or authored initial values.
 * Original door and sequence behavior remains responsible for later transitions.
 */
#include "DoorRegeneration.h"

#include <algorithm>
#include <type_traits>
#include <cstring>

#include "plugin.h"
#include "Native/NativeApi.h"
#include "Services/Regeneration/TimelineDeviceRegeneration.h"

#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "CoreUObject_classes.hpp"

namespace Replay
{
#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))
    DoorRegeneration::DoorRegeneration(IPluginSelf* self, std::span<const DoorResetTarget> targets)
        : _targets(targets), _self(self)
    {
    }

    bool DoorRegeneration::Prepare(SDK::ACrGameStateBase* gameState)
    {
        if (_self == nullptr || _self->hooks == nullptr
            || _self->hooks->ObjectProperties == nullptr
            || !_self->hooks->ObjectProperties->IsReady() || gameState == nullptr)
        {
            return false;
        }

        auto* properties = _self->hooks->ObjectProperties;
        _property = properties->FindPropertyOnObject(gameState, "MegamachineDoors");
        if (_property == nullptr || properties->GetPropertyArrayDim(_property) != 1
            || properties->GetPropertySize(_property)
                != sizeof(SDK::TMap<SDK::FGuid, SDK::FMegamachineDoorSaveData>)
            || !ValidateMapProperties(_property))
        {
            return false;
        }

        _gameState = gameState;
        _map = NativeApi::Functions().Mapped.MegamachineDoors.In(gameState);
        if (_map == nullptr || !ReadMapSnapshot(&_recordsBefore))
        {
            _gameState = nullptr;
            _map = nullptr;
            _property = nullptr;
            return false;
        }

        _targetRecordsBefore = CountPresentTargets(_recordsBefore);
        _prepared = true;
        return true;
    }

    bool DoorRegeneration::ValidatePreparedState() const
    {
        if (!_prepared || _gameState == nullptr || _property == nullptr || _map == nullptr
            || _self == nullptr || _self->hooks == nullptr
            || _self->hooks->ObjectProperties == nullptr
            || _self->hooks->ObjectProperties->GetPropertyRawPtr(_gameState, _property) != _map)
        {
            return false;
        }

        std::vector<DoorRecordSnapshot> currentRecords;
        return ReadMapSnapshot(&currentRecords) && RecordsEqual(currentRecords, _recordsBefore);
    }

    DoorRegeneration::CommitResult DoorRegeneration::Commit()
    {
        CommitResult result{};
        if (!ValidatePreparedState())
        {
            return result;
        }

        result.EntriesBefore = _recordsBefore.size();
        result.TargetsPresent = _targetRecordsBefore;
        for (const DoorResetTarget& target : _targets)
        {
            if (!ApplyTargetReset(target, &result))
            {
                return result;
            }
        }

        std::vector<DoorRecordSnapshot> recordsAfter;
        if (!ReadMapSnapshot(&recordsAfter)
            || !VerifyPostResetRecords(recordsAfter, _recordsBefore))
        {
            return result;
        }

        result.EntriesAfter = recordsAfter.size();
        result.RecordsPreserved = recordsAfter.size() - result.RecordsUpdated;
        result.Succeeded = result.RecordsRemoved + result.RecordsUpdated
            == result.TargetsPresent
            && recordsAfter.size() + result.RecordsRemoved == result.EntriesBefore;
        return result;
    }

    bool DoorRegeneration::ApplyTargetReset(const DoorResetTarget& target,
        CommitResult* result)
    {
        if (result == nullptr || _map == nullptr || _property == nullptr)
        {
            return false;
        }

        std::int32_t targetIndex = -1;
        if (!FindCurrentDoorIndex(target.Guid, &targetIndex))
        {
            return false;
        }

        if (targetIndex < 0)
        {
            return true;
        }

        auto* typedMap = static_cast<SDK::TMap<SDK::FGuid,
            SDK::FMegamachineDoorSaveData>*>(_map);
        if (!MatchesGuid((*typedMap)[targetIndex].Key(), target.Guid))
        {
            return false;
        }

        if (target.InitialState.has_value())
        {
            auto& data = (*typedMap)[targetIndex].Value();
            if (!ApplyInitialState(*target.InitialState, &data))
            {
                return false;
            }

            ++result->RecordsUpdated;
            return true;
        }

        if (!TimelineDeviceRegeneration::RemoveMapEntry(
            _property, _map, targetIndex))
        {
            return false;
        }

        ++result->RecordsRemoved;
        return true;
    }

    bool DoorRegeneration::ReadMapSnapshot(
        std::vector<DoorRecordSnapshot>* records) const
    {
        if (records == nullptr || _map == nullptr || _property == nullptr
            || _self == nullptr || _self->hooks == nullptr
            || _self->hooks->ObjectProperties == nullptr || !ValidateMapProperties(_property))
        {
            return false;
        }

        return ReadMapEntries(records);
    }

    bool DoorRegeneration::ValidateMapProperties(void* mapProperty) const
    {
        if (mapProperty == nullptr || _self == nullptr || _self->hooks == nullptr
            || _self->hooks->ObjectProperties == nullptr)
        {
            return false;
        }

        auto* reflectedProperty = static_cast<SDK::FProperty*>(mapProperty);
        if (reflectedProperty->ClassPrivate == nullptr
            || (reflectedProperty->ClassPrivate->CastFlags
                & static_cast<std::uint64_t>(SDK::EClassCastFlags::MapProperty)) == 0)
        {
            return false;
        }

        auto* map = static_cast<SDK::FMapProperty*>(mapProperty);
        SDK::FProperty* keyProperty = map->KeyProperty;
        SDK::FProperty* valueProperty = map->ValueProperty;
        auto* properties = _self->hooks->ObjectProperties;
        if (keyProperty == nullptr || valueProperty == nullptr
            || properties->GetPropertyArrayDim(keyProperty) != 1
            || properties->GetPropertyArrayDim(valueProperty) != 1
            || properties->GetPropertySize(keyProperty) != sizeof(SDK::FGuid)
            || properties->GetPropertySize(valueProperty)
                != sizeof(SDK::FMegamachineDoorSaveData))
        {
            return false;
        }

        char keyName[64]{};
        char valueName[96]{};
        return properties->GetPropertyStructTypeName(keyProperty, keyName, sizeof(keyName))
            && properties->GetPropertyStructTypeName(valueProperty, valueName, sizeof(valueName))
            && std::strcmp(keyName, "Guid") == 0
            && std::strcmp(valueName, "MegamachineDoorSaveData") == 0;
    }

    bool DoorRegeneration::ReadMapEntries(
        std::vector<DoorRecordSnapshot>* records) const
    {
        auto* typedMap = static_cast<SDK::TMap<SDK::FGuid,
            SDK::FMegamachineDoorSaveData>*>(_map);
        if (!typedMap->IsValid())
        {
            return false;
        }

        records->clear();
        for (std::int32_t internalIndex = 0; internalIndex < typedMap->Max(); ++internalIndex)
        {
            if (!typedMap->IsValidIndex(internalIndex))
            {
                continue;
            }

            const auto& entry = (*typedMap)[internalIndex];
            if (!AppendUniqueRecordSnapshot(records, entry.Key(), entry.Value()))
            {
                return false;
            }
        }

        std::sort(records->begin(), records->end(),
            [](const DoorRecordSnapshot& left, const DoorRecordSnapshot& right)
            {
                return left.Guid < right.Guid;
            });
        for (std::size_t index = 1; index < records->size(); ++index)
        {
            if ((*records)[index - 1].Guid == (*records)[index].Guid)
            {
                return false;
            }
        }
        return records->size() == static_cast<std::size_t>(typedMap->Num());
    }

    bool DoorRegeneration::AppendUniqueRecordSnapshot(
        std::vector<DoorRecordSnapshot>* records, const SDK::FGuid& guid,
        const SDK::FMegamachineDoorSaveData& data)
    {
        if (records == nullptr)
        {
            return false;
        }

        DoorRecordSnapshot record{};
        record.Guid = {static_cast<std::uint32_t>(guid.A),
            static_cast<std::uint32_t>(guid.B), static_cast<std::uint32_t>(guid.C),
            static_cast<std::uint32_t>(guid.D)};
        record.StateInside = static_cast<std::uint8_t>(REPLAY_MAPPED_VALUE(DoorInsideState,
            &data, decltype(SDK::FMegamachineDoorSaveData::State_Inside)));
        record.StateOutside = static_cast<std::uint8_t>(REPLAY_MAPPED_VALUE(DoorOutsideState,
            &data, decltype(SDK::FMegamachineDoorSaveData::State_Outside)));
        record.WasOpened = REPLAY_MAPPED_VALUE(DoorSaveWasOpened, &data,
            decltype(SDK::FMegamachineDoorSaveData::bWasOpened));
        record.ExternalLock = REPLAY_MAPPED_VALUE(DoorExternalLock, &data,
            decltype(SDK::FMegamachineDoorSaveData::bExternalLock));
        record.WasUnlocked = REPLAY_MAPPED_VALUE(DoorUnlocked, &data,
            decltype(SDK::FMegamachineDoorSaveData::bWasUnlocked));
        records->push_back(record);
        return true;
    }

    bool DoorRegeneration::FindCurrentDoorIndex(const GuidWords& guid,
        std::int32_t* internalIndex) const
    {
        if (internalIndex == nullptr || _map == nullptr)
        {
            return false;
        }

        auto* typedMap = static_cast<SDK::TMap<SDK::FGuid,
            SDK::FMegamachineDoorSaveData>*>(_map);
        *internalIndex = -1;
        for (std::int32_t index = 0; index < typedMap->Max(); ++index)
        {
            if (!typedMap->IsValidIndex(index)
                || !MatchesGuid((*typedMap)[index].Key(), guid))
            {
                continue;
            }

            if (*internalIndex >= 0)
            {
                return false;
            }

            *internalIndex = index;
        }

        return true;
    }

    bool DoorRegeneration::MatchesGuid(const SDK::FGuid& guid,
        const GuidWords& words)
    {
        return static_cast<std::uint32_t>(guid.A) == words[0]
            && static_cast<std::uint32_t>(guid.B) == words[1]
            && static_cast<std::uint32_t>(guid.C) == words[2]
            && static_cast<std::uint32_t>(guid.D) == words[3];
    }

    bool DoorRegeneration::EqualRecords(const DoorRecordSnapshot& left,
        const DoorRecordSnapshot& right)
    {
        return left.Guid == right.Guid && left.StateInside == right.StateInside
            && left.StateOutside == right.StateOutside && left.WasOpened == right.WasOpened
            && left.ExternalLock == right.ExternalLock && left.WasUnlocked == right.WasUnlocked;
    }

    const DoorResetTarget* DoorRegeneration::FindTarget(const GuidWords& guid) const
    {
        const auto match = std::find_if(_targets.begin(), _targets.end(),
            [&guid](const DoorResetTarget& target) { return target.Guid == guid; });
        return match == _targets.end() ? nullptr : &*match;
    }

    bool DoorRegeneration::ApplyInitialState(const DoorInitialState& initialState,
        SDK::FMegamachineDoorSaveData* data)
    {
        if (data == nullptr)
        {
            return false;
        }

        REPLAY_MAPPED_VALUE(DoorInsideState, data,
            decltype(SDK::FMegamachineDoorSaveData::State_Inside)) =
            static_cast<decltype(SDK::FMegamachineDoorSaveData::State_Inside)>(initialState.StateInside);
        REPLAY_MAPPED_VALUE(DoorOutsideState, data,
            decltype(SDK::FMegamachineDoorSaveData::State_Outside)) =
            static_cast<decltype(SDK::FMegamachineDoorSaveData::State_Outside)>(initialState.StateOutside);
        REPLAY_MAPPED_VALUE(DoorSaveWasOpened, data,
            decltype(SDK::FMegamachineDoorSaveData::bWasOpened)) = initialState.WasOpened;
        REPLAY_MAPPED_VALUE(DoorExternalLock, data,
            decltype(SDK::FMegamachineDoorSaveData::bExternalLock)) = initialState.ExternalLock;
        REPLAY_MAPPED_VALUE(DoorUnlocked, data,
            decltype(SDK::FMegamachineDoorSaveData::bWasUnlocked)) = initialState.WasUnlocked;
        return true;
    }

    bool DoorRegeneration::RecordsEqual(
        const std::vector<DoorRecordSnapshot>& left,
        const std::vector<DoorRecordSnapshot>& right)
    {
        if (left.size() != right.size())
        {
            return false;
        }

        for (std::size_t index = 0; index < left.size(); ++index)
        {
            if (!EqualRecords(left[index], right[index]))
            {
                return false;
            }
        }

        return true;
    }

    std::size_t DoorRegeneration::CountPresentTargets(
        const std::vector<DoorRecordSnapshot>& records) const
    {
        return static_cast<std::size_t>(std::count_if(records.begin(), records.end(),
            [this](const DoorRecordSnapshot& record)
            {
                return FindTarget(record.Guid) != nullptr;
            }));
    }

    bool DoorRegeneration::VerifyPostResetRecords(
        const std::vector<DoorRecordSnapshot>& recordsAfter,
        const std::vector<DoorRecordSnapshot>& recordsBefore) const
    {
        std::vector<DoorRecordSnapshot> expectedRecords;
        expectedRecords.reserve(recordsBefore.size());
        for (const DoorRecordSnapshot& record : recordsBefore)
        {
            const DoorResetTarget* target = FindTarget(record.Guid);
            if (target == nullptr)
            {
                expectedRecords.push_back(record);
                continue;
            }

            if (target->InitialState)
            {
                const auto& initial = *target->InitialState;
                expectedRecords.push_back({record.Guid, initial.StateInside, initial.StateOutside,
                    initial.WasOpened, initial.ExternalLock, initial.WasUnlocked});
            }
        }

        return RecordsEqual(recordsAfter, expectedRecords);
    }
}
