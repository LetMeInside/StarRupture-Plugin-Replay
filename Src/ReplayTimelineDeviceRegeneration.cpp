/**
 * Removes the backup generator's one native timeline save record so ordinary
 * streaming initializes its authored inactive state and socket infections.
 */
#include "ReplayTimelineDeviceRegeneration.h"

#include <algorithm>
#include <cstring>
#include <cstddef>

#include "plugin.h"
#include "ReplayNativeBindings.h"

#ifdef MODLOADER_CLIENT_BUILD
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#endif

namespace Replay
{
    std::uintptr_t ReplayTimelineDeviceRegeneration::_mapHelperConstructor = 0;
    std::uintptr_t ReplayTimelineDeviceRegeneration::_mapHelperRemoveAt = 0;

    /** Retains the ModLoader property service needed for reflected native map access. */
    ReplayTimelineDeviceRegeneration::ReplayTimelineDeviceRegeneration(IPluginSelf* self)
        : _self(self)
    {
    }

    /** Resolves both callable helper operations through the matched version map and binary fingerprints. */
    bool ReplayTimelineDeviceRegeneration::ResolveBindings(IPluginSelf* self,
        IPluginHookScanner* scanner)
    {
#ifdef MODLOADER_CLIENT_BUILD
        _mapHelperConstructor = ReplayNativeBindings::ResolveNativeAddress(scanner, self,
            "FScriptMapHelper::FScriptMapHelper(FMapProperty,Map)",
            "48 89 5C 24 08 57 48 83 EC 20 4C 8B 4A 70 48 8B D9 48 8B 4A 78 49 8B F8",
            PLUGIN_SCAN_FUNCTION_START);
        _mapHelperRemoveAt = ReplayNativeBindings::ResolveNativeAddress(scanner, self,
            "FScriptMapHelper::RemoveAt",
            "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 30 0F B6 41 30 41 8B F8 48",
            PLUGIN_SCAN_FUNCTION_START);
        return _mapHelperConstructor != 0 && _mapHelperRemoveAt != 0;
#else
        (void)self;
        (void)scanner;
        _mapHelperConstructor = 0;
        _mapHelperRemoveAt = 0;
        return false;
#endif
    }

    /** Validates and snapshots the exact map entry before any reset component commits. */
    bool ReplayTimelineDeviceRegeneration::Prepare(SDK::ACrGameStateBase* gameState)
    {
#ifdef MODLOADER_CLIENT_BUILD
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
        _map = properties->GetPropertyRawPtr(gameState, _property);
        if (_map == nullptr || !ReadMapSnapshot(&_entryCount, &targetIndex, &_unrelatedGuids))
        {
            _gameState = nullptr;
            _map = nullptr;
            _property = nullptr;
            return false;
        }

        _targetPresent = targetIndex >= 0;
        _prepared = true;
        return true;
#else
        (void)gameState;
        return false;
#endif
    }

    /** Confirms the live map still matches the prepared key and entry snapshot. */
    bool ReplayTimelineDeviceRegeneration::ValidatePreparedState() const
    {
#ifdef MODLOADER_CLIENT_BUILD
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
            && unrelatedGuids == _unrelatedGuids;
#else
        return false;
#endif
    }

    /** Removes only the generator key and verifies unrelated keys remain present. */
    ReplayTimelineDeviceRegeneration::CommitResult ReplayTimelineDeviceRegeneration::Commit()
    {
        CommitResult result{};
#ifdef MODLOADER_CLIENT_BUILD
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
                || !IsGeneratorGuid((*typedMap)[targetIndex].Key())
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
#endif
        return result;
    }

    /** Identifies the one authored generator without calling SDK GetGuid wrappers. */
    bool ReplayTimelineDeviceRegeneration::IsGeneratorGuid(const SDK::FGuid& guid)
    {
#ifdef MODLOADER_CLIENT_BUILD
        const SDK::FGuid targetGuid = GeneratorGuid();
        return guid.A == targetGuid.A && guid.B == targetGuid.B
            && guid.C == targetGuid.C && guid.D == targetGuid.D;
#else
        (void)guid;
        return false;
#endif
    }

    /** Reads the reflected map and captures the target index and unrelated GUIDs. */
    bool ReplayTimelineDeviceRegeneration::ReadMapSnapshot(std::size_t* entryCount,
        std::int32_t* targetInternalIndex,
        std::vector<GuidWords>* unrelatedGuids) const
    {
#ifdef MODLOADER_CLIENT_BUILD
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
#else
        (void)entryCount;
        (void)targetInternalIndex;
        (void)unrelatedGuids;
        return false;
#endif
    }

    /** Walks map keys with their engine layout and snapshots all non-target GUIDs. */
    bool ReplayTimelineDeviceRegeneration::ReadMapEntries(void* mapProperty, void* keyProperty,
        std::size_t* entryCount, std::int32_t* targetInternalIndex,
        std::vector<GuidWords>* unrelatedGuids) const
    {
#ifdef MODLOADER_CLIENT_BUILD
        if (mapProperty == nullptr || keyProperty == nullptr || entryCount == nullptr
            || targetInternalIndex == nullptr || unrelatedGuids == nullptr)
        {
            return false;
        }

        const SDK::FGuid targetGuid = GeneratorGuid();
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
#else
        (void)mapProperty;
        (void)keyProperty;
        (void)entryCount;
        (void)targetInternalIndex;
        (void)unrelatedGuids;
        return false;
#endif
    }

    /** Records the target map slot or copies one unrelated native GUID key. */
    bool ReplayTimelineDeviceRegeneration::ReadMapEntryKey(const void* key,
        const SDK::FGuid& targetGuid, std::int32_t internalIndex,
        std::int32_t* targetInternalIndex, std::vector<GuidWords>* unrelatedGuids) const
    {
#ifdef MODLOADER_CLIENT_BUILD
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
#else
        (void)key;
        (void)targetGuid;
        (void)internalIndex;
        (void)targetInternalIndex;
        (void)unrelatedGuids;
        return false;
#endif
    }

    /** Validates the reflected key/value types and returns their native properties. */
    bool ReplayTimelineDeviceRegeneration::ValidateMapProperties(void* mapProperty,
        void** keyProperty, void** valueProperty) const
    {
#ifdef MODLOADER_CLIENT_BUILD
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
#else
        (void)mapProperty;
        (void)keyProperty;
        (void)valueProperty;
        return false;
#endif
    }

#ifdef MODLOADER_CLIENT_BUILD
    /** Returns the stable authored GUID from the placed generator Blueprint default. */
    SDK::FGuid ReplayTimelineDeviceRegeneration::GeneratorGuid()
    {
        SDK::FGuid guid{};
        guid.A = static_cast<std::int32_t>(0x7984FF2Eu);
        guid.B = static_cast<std::int32_t>(0x4A0214FEu);
        guid.C = static_cast<std::int32_t>(0x8233C399u);
        guid.D = static_cast<std::int32_t>(0xEE6D251Cu);
        return guid;
    }
#endif

    /** Constructs Unreal's reflected helper and removes one validated sparse-map slot. */
    bool ReplayTimelineDeviceRegeneration::RemoveMapEntry(void* mapProperty, void* map,
        std::int32_t internalIndex)
    {
#ifdef MODLOADER_CLIENT_BUILD
        if (mapProperty == nullptr || map == nullptr || internalIndex < 0
            || _mapHelperConstructor == 0 || _mapHelperRemoveAt == 0)
        {
            return false;
        }

        using ConstructHelper = void(__fastcall*)(void*, const void*, const void*);
        using RemoveAt = void(__fastcall*)(void*, std::int32_t, std::int32_t);
        alignas(16) std::byte helperStorage[128]{};
        auto constructHelper = reinterpret_cast<ConstructHelper>(_mapHelperConstructor);
        auto removeAt = reinterpret_cast<RemoveAt>(_mapHelperRemoveAt);
        constructHelper(helperStorage, mapProperty, map);
        removeAt(helperStorage, internalIndex, 1);
        return true;
#else
        (void)mapProperty;
        (void)map;
        (void)internalIndex;
        return false;
#endif
    }
}
