/**
 * Restores verified FE1 door records through native removal or authored initial values.
 * Original door and sequence behavior remains responsible for later transitions.
 */
#include "ReplayDoorRegeneration.h"

#include <algorithm>
#include <cstring>

#include "plugin.h"
#include "ReplayTimelineDeviceRegeneration.h"

#ifdef MODLOADER_CLIENT_BUILD
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "CoreUObject_classes.hpp"
#endif

namespace Replay
{
    ReplayDoorRegeneration::ReplayDoorRegeneration(IPluginSelf* self)
        : _self(self)
    {
    }

    bool ReplayDoorRegeneration::Prepare(SDK::ACrGameStateBase* gameState)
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

    bool ReplayDoorRegeneration::ValidatePreparedState() const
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

    ReplayDoorRegeneration::CommitResult ReplayDoorRegeneration::Commit()
    {
        CommitResult result{};
#ifdef MODLOADER_CLIENT_BUILD
        if (!ValidatePreparedState())
        {
            return result;
        }

        result.EntriesBefore = _recordsBefore.size();
        result.TargetsPresent = _targetRecordsBefore;
        for (const GuidWords& targetGuid : TargetGuids())
        {
            if (!ApplyTargetReset(targetGuid, &result))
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

    bool ReplayDoorRegeneration::ApplyTargetReset(const GuidWords& guid,
        CommitResult* result)
    {
#ifdef MODLOADER_CLIENT_BUILD
        if (result == nullptr || _map == nullptr || _property == nullptr)
        {
            return false;
        }

        std::int32_t targetIndex = -1;
        if (!FindCurrentDoorIndex(guid, &targetIndex))
        {
            return false;
        }

        if (targetIndex < 0)
        {
            return true;
        }

        auto* typedMap = static_cast<SDK::TMap<SDK::FGuid,
            SDK::FMegamachineDoorSaveData>*>(_map);
        if (!MatchesGuid((*typedMap)[targetIndex].Key(), guid))
        {
            return false;
        }

        if (IsInfectionControllerDoorGuid(guid))
        {
            auto& data = (*typedMap)[targetIndex].Value();
            if (!ApplyInfectedDoorInitialState(guid, &data))
            {
                return false;
            }

            ++result->RecordsUpdated;
            return true;
        }

        if (!ReplayTimelineDeviceRegeneration::RemoveMapEntry(
            _property, _map, targetIndex))
        {
            return false;
        }

        ++result->RecordsRemoved;
        return true;
#else
        (void)guid;
        (void)result;
        return false;
#endif
    }

    std::size_t ReplayDoorRegeneration::TargetCount()
    {
        return TargetGuids().size();
    }

    const std::array<ReplayDoorRegeneration::GuidWords, 7>&
        ReplayDoorRegeneration::InfectionControllerDoorGuids()
    {
        static const std::array<GuidWords, 7> guids =
        {{
            {0xD1986967u, 0x4A70E8F9u, 0x643EB78Du, 0x22196138u},
            {0x06D59FE7u, 0x4474BDF0u, 0x58DBE988u, 0xC0440BD6u},
            {0xAF5C80FBu, 0x4DAF5371u, 0x7AC588B1u, 0x8CDA9C88u},
            {0xC6F6B7D0u, 0x4F8E3803u, 0x8728A9B4u, 0xFC53FF3Au},
            {0x27292419u, 0x41EC2BC6u, 0x9650EEBAu, 0x7F25ACF2u},
            {0xD2193A0Du, 0x439B13FBu, 0x0F7D758Au, 0xA2D9D498u},
            {0xA5A1BD63u, 0x4CF093A7u, 0x265E4F81u, 0x8808DA7Bu}
        }};
        return guids;
    }

    const std::array<ReplayDoorRegeneration::GuidWords, 34>&
        ReplayDoorRegeneration::TargetGuids()
    {
        static const std::array<GuidWords, 34> guids =
        {{
            {0x06D59FE7u, 0x4474BDF0u, 0x58DBE988u, 0xC0440BD6u},
            {0x1ABCFCE9u, 0x4223E9AFu, 0x20692183u, 0x82019EAFu},
            {0x27292419u, 0x41EC2BC6u, 0x9650EEBAu, 0x7F25ACF2u},
            {0x2B01D736u, 0x47130FBCu, 0xFDE08FBCu, 0x490F177Du},
            {0x31A20DD3u, 0x47933E4Bu, 0x3FBCB88Bu, 0x828323F6u},
            {0x379E2EC8u, 0x44BF4A52u, 0x9C6B58A1u, 0x55542DF5u},
            {0x4D52F2F5u, 0x497ED9E3u, 0xF3F623AAu, 0xDC7E5A2Eu},
            {0x51024D4Eu, 0x42164ACDu, 0xEFC3CDA1u, 0x338F5822u},
            {0x53A59276u, 0x43619895u, 0x1A646899u, 0xF7910F14u},
            {0x65AA6F3Eu, 0x4D804F6Au, 0x292B7E94u, 0x8B48826Eu},
            {0x67ADD916u, 0x471E88C5u, 0x31D60994u, 0xE42C44C0u},
            {0x7107B93Cu, 0x4E5CCD2Fu, 0xDD12B9A6u, 0x4B3CC61Eu},
            {0x75EC72BBu, 0x463FB61Cu, 0x45BA10B8u, 0x38B069AFu},
            {0x790917D9u, 0x40766665u, 0xBBA90BA5u, 0x11AC97FAu},
            {0x7BAED904u, 0x4523A8E5u, 0x3011F4B5u, 0x162A6C87u},
            {0x8D5C7AAEu, 0x408DB6D1u, 0x0A0B6690u, 0x37844B58u},
            {0x903B30BFu, 0x4CAC5A49u, 0xE2435081u, 0x6B1E16ABu},
            {0x9127A8BCu, 0x4647DD68u, 0xB9B155ABu, 0x9F95F895u},
            {0x948A6B5Fu, 0x4B917384u, 0x6C895585u, 0x11E3466Au},
            {0xA5A1BD63u, 0x4CF093A7u, 0x265E4F81u, 0x8808DA7Bu},
            {0xAA616F2Du, 0x4BF163F1u, 0x106B06B1u, 0xF2CAE3C5u},
            {0xAF5C80FBu, 0x4DAF5371u, 0x7AC588B1u, 0x8CDA9C88u},
            {0xAFD80C6Du, 0x4398B69Cu, 0xE0C36AB5u, 0x01950F0Bu},
            {0xB3AE2351u, 0x41EB0ACEu, 0xCC48338Au, 0x4C85B0EBu},
            {0xB5D965ACu, 0x411CE01Du, 0x01DF908Fu, 0x1CD39A77u},
            {0xC6F6B7D0u, 0x4F8E3803u, 0x8728A9B4u, 0xFC53FF3Au},
            {0xCC2785D3u, 0x47E6337Cu, 0x957227A1u, 0xFF865389u},
            {0xD1986967u, 0x4A70E8F9u, 0x643EB78Du, 0x22196138u},
            {0xD2193A0Du, 0x439B13FBu, 0x0F7D758Au, 0xA2D9D498u},
            {0xD688A1FBu, 0x4ED48AF4u, 0x90882185u, 0x2CA79A9Bu},
            {0xD8B46445u, 0x4AD35FC3u, 0xF99B4EA3u, 0x4D6B2293u},
            {0xE3981523u, 0x4CA1BD94u, 0x176167A4u, 0x7100C537u},
            {0xF8B4570Cu, 0x43C6C008u, 0x96707289u, 0x3E5CD517u},
            {0xFC233AD8u, 0x459672E1u, 0xE936E081u, 0x757C5CE3u}
        }};
        return guids;
    }

    bool ReplayDoorRegeneration::ReadMapSnapshot(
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

    bool ReplayDoorRegeneration::ValidateMapProperties(void* mapProperty) const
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

    bool ReplayDoorRegeneration::ReadMapEntries(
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

    bool ReplayDoorRegeneration::AppendUniqueRecordSnapshot(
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

    bool ReplayDoorRegeneration::FindCurrentDoorIndex(const GuidWords& guid,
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

    bool ReplayDoorRegeneration::MatchesGuid(const SDK::FGuid& guid,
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

    bool ReplayDoorRegeneration::EqualRecords(const DoorRecordSnapshot& left,
        const DoorRecordSnapshot& right)
    {
        return left.Guid == right.Guid && left.StateInside == right.StateInside
            && left.StateOutside == right.StateOutside && left.WasOpened == right.WasOpened
            && left.ExternalLock == right.ExternalLock && left.WasUnlocked == right.WasUnlocked;
    }

    bool ReplayDoorRegeneration::IsTargetGuid(const GuidWords& guid)
    {
        return std::find(TargetGuids().begin(), TargetGuids().end(), guid)
            != TargetGuids().end();
    }

    bool ReplayDoorRegeneration::IsInfectionControllerDoorGuid(const GuidWords& guid)
    {
        return std::find(InfectionControllerDoorGuids().begin(),
            InfectionControllerDoorGuids().end(), guid)
            != InfectionControllerDoorGuids().end();
    }

#ifdef MODLOADER_CLIENT_BUILD
    bool ReplayDoorRegeneration::ApplyInfectedDoorInitialState(const GuidWords& guid,
        SDK::FMegamachineDoorSaveData* data)
    {
        if (data == nullptr)
        {
            return false;
        }

        DoorRecordSnapshot initialState{};
        initialState.Guid = guid;
        SetInfectedDoorInitialState(&initialState);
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

    void ReplayDoorRegeneration::SetInfectedDoorInitialState(
        DoorRecordSnapshot* record)
    {
        if (record == nullptr)
        {
            return;
        }

        record->StateInside = InfectedDoorStateValue;
        record->StateOutside = InfectedDoorStateValue;
        record->WasOpened = false;
        record->ExternalLock = false;
        record->WasUnlocked = false;
    }

    bool ReplayDoorRegeneration::RecordsEqual(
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

    std::size_t ReplayDoorRegeneration::CountPresentTargets(
        const std::vector<DoorRecordSnapshot>& records)
    {
        return static_cast<std::size_t>(std::count_if(records.begin(), records.end(),
            [](const DoorRecordSnapshot& record)
            {
                return ReplayDoorRegeneration::IsTargetGuid(record.Guid);
            }));
    }

    bool ReplayDoorRegeneration::VerifyPostResetRecords(
        const std::vector<DoorRecordSnapshot>& recordsAfter,
        const std::vector<DoorRecordSnapshot>& recordsBefore)
    {
        std::vector<DoorRecordSnapshot> expectedRecords;
        expectedRecords.reserve(recordsBefore.size());
        for (const DoorRecordSnapshot& record : recordsBefore)
        {
            if (!IsTargetGuid(record.Guid))
            {
                expectedRecords.push_back(record);
                continue;
            }

            if (IsInfectionControllerDoorGuid(record.Guid))
            {
                DoorRecordSnapshot infectedRecord = record;
                SetInfectedDoorInitialState(&infectedRecord);
                expectedRecords.push_back(infectedRecord);
            }
        }

        return RecordsEqual(recordsAfter, expectedRecords);
    }
}
