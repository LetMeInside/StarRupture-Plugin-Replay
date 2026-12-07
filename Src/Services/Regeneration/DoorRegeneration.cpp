/**
 * Restores verified door records through native removal or authored initial values.
 * Original door and sequence behavior remains responsible for later transitions.
 */
#include "DoorRegeneration.h"

#include <algorithm>
#include <cstring>

#include "plugin.h"
#include "Services/Regeneration/TimelineDeviceRegeneration.h"

#ifdef MODLOADER_CLIENT_BUILD
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "CoreUObject_classes.hpp"
#endif

namespace Replay
{
    DoorRegeneration::DoorRegeneration(IPluginSelf* self, std::span<const DoorResetTarget> targets)
        : _targets(targets), _self(self)
    {
    }

    bool DoorRegeneration::Prepare(SDK::ACrGameStateBase* gameState)
    {
#ifdef MODLOADER_CLIENT_BUILD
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
        _map = properties->GetPropertyRawPtr(gameState, _property);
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
#else
        (void)gameState;
        return false;
#endif
    }

    bool DoorRegeneration::ValidatePreparedState() const
    {
#ifdef MODLOADER_CLIENT_BUILD
        if (!_prepared || _gameState == nullptr || _property == nullptr || _map == nullptr
            || _self == nullptr || _self->hooks == nullptr
            || _self->hooks->ObjectProperties == nullptr
            || _self->hooks->ObjectProperties->GetPropertyRawPtr(_gameState, _property) != _map)
        {
            return false;
        }

        std::vector<DoorRecordSnapshot> currentRecords;
        return ReadMapSnapshot(&currentRecords) && RecordsEqual(currentRecords, _recordsBefore);
#else
        return false;
#endif
    }

    DoorRegeneration::CommitResult DoorRegeneration::Commit()
    {
        CommitResult result{};
#ifdef MODLOADER_CLIENT_BUILD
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
#endif
        return result;
    }

    bool DoorRegeneration::ApplyTargetReset(const DoorResetTarget& target,
        CommitResult* result)
    {
#ifdef MODLOADER_CLIENT_BUILD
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
#else
        (void)target;
        (void)result;
        return false;
#endif
    }

    bool DoorRegeneration::ReadMapSnapshot(
        std::vector<DoorRecordSnapshot>* records) const
    {
#ifdef MODLOADER_CLIENT_BUILD
        if (records == nullptr || _map == nullptr || _property == nullptr
            || _self == nullptr || _self->hooks == nullptr
            || _self->hooks->ObjectProperties == nullptr || !ValidateMapProperties(_property))
        {
            return false;
        }

        return ReadMapEntries(records);
#else
        (void)records;
        return false;
#endif
    }

    bool DoorRegeneration::ValidateMapProperties(void* mapProperty) const
    {
#ifdef MODLOADER_CLIENT_BUILD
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
#else
        (void)mapProperty;
        return false;
#endif
    }

    bool DoorRegeneration::ReadMapEntries(
        std::vector<DoorRecordSnapshot>* records) const
    {
#ifdef MODLOADER_CLIENT_BUILD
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
        return records->size() == static_cast<std::size_t>(typedMap->Num());
#else
        (void)records;
        return false;
#endif
    }

    bool DoorRegeneration::AppendUniqueRecordSnapshot(
        std::vector<DoorRecordSnapshot>* records, const SDK::FGuid& guid,
        const SDK::FMegamachineDoorSaveData& data)
    {
#ifdef MODLOADER_CLIENT_BUILD
        if (records == nullptr)
        {
            return false;
        }

        DoorRecordSnapshot record{};
        record.Guid = {static_cast<std::uint32_t>(guid.A),
            static_cast<std::uint32_t>(guid.B), static_cast<std::uint32_t>(guid.C),
            static_cast<std::uint32_t>(guid.D)};
        record.StateInside = static_cast<std::uint8_t>(data.State_Inside);
        record.StateOutside = static_cast<std::uint8_t>(data.State_Outside);
        record.WasOpened = data.bWasOpened;
        record.ExternalLock = data.bExternalLock;
        record.WasUnlocked = data.bWasUnlocked;
        if (std::find_if(records->begin(), records->end(),
            [&record](const DoorRecordSnapshot& existing)
            {
                return existing.Guid == record.Guid;
            }) != records->end())
        {
            return false;
        }

        records->push_back(record);
        return true;
#else
        (void)records;
        (void)guid;
        (void)data;
        return false;
#endif
    }

    bool DoorRegeneration::FindCurrentDoorIndex(const GuidWords& guid,
        std::int32_t* internalIndex) const
    {
#ifdef MODLOADER_CLIENT_BUILD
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
#else
        (void)guid;
        (void)internalIndex;
        return false;
#endif
    }

    bool DoorRegeneration::MatchesGuid(const SDK::FGuid& guid,
        const GuidWords& words)
    {
#ifdef MODLOADER_CLIENT_BUILD
        return static_cast<std::uint32_t>(guid.A) == words[0]
            && static_cast<std::uint32_t>(guid.B) == words[1]
            && static_cast<std::uint32_t>(guid.C) == words[2]
            && static_cast<std::uint32_t>(guid.D) == words[3];
#else
        (void)guid;
        (void)words;
        return false;
#endif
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

#ifdef MODLOADER_CLIENT_BUILD
    bool DoorRegeneration::ApplyInitialState(const DoorInitialState& initialState,
        SDK::FMegamachineDoorSaveData* data)
    {
        if (data == nullptr)
        {
            return false;
        }

        data->State_Inside = static_cast<decltype(data->State_Inside)>(
            initialState.StateInside);
        data->State_Outside = static_cast<decltype(data->State_Outside)>(
            initialState.StateOutside);
        data->bWasOpened = initialState.WasOpened;
        data->bExternalLock = initialState.ExternalLock;
        data->bWasUnlocked = initialState.WasUnlocked;
        return true;
    }
#endif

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
