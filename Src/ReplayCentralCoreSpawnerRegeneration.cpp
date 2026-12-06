/**
 * Rearms one authored FE1 Central Core spawner using native Mass ownership state.
 * It reads the live persistent registry and removes only the matching executed GUID.
 */
#include "ReplayCentralCoreSpawnerRegeneration.h"

#include <algorithm>
#include <cwchar>

#include "plugin.h"
#include "plugin_helpers.h"
#include "ReplayNativeBindings.h"

#ifdef MODLOADER_CLIENT_BUILD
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
#endif

namespace Replay
{
    namespace
    {
        constexpr std::int32_t ClientBuild = 130045;
        constexpr std::int32_t EntityRegistrationsCandidateOffset = 0x90;
        constexpr std::int32_t ExecutedSpawnerGuidsCandidateOffset = 0x1D0;
        constexpr std::array<std::uint32_t, 4> CentralCoreSpawnerWords{
            0x2C18AEDCu, 0x4CC56626u, 0x391DF599u, 0xC2720697u};
        constexpr std::array<std::uint32_t, 4> EntryTerminalSpawnerWords{
            0x24D90FDEu, 0x4DA53C03u, 0xCBB0C6ACu, 0x48278D3Du};
        constexpr wchar_t CentralCoreConfigPath[] =
            L"/Game/Chimera/Buildings/ForgottenEngine/MegaMachine/EngineControlStation/"
            L"DA_ForgottenEngine_EngineControlStation."
            L"DA_ForgottenEngine_EngineControlStation";
        constexpr char CentralCoreSpawnerClassName[] = "CrSimpleBuildingMassSpawner";
    }

    std::uintptr_t ReplayCentralCoreSpawnerRegeneration::_removeExecutedSpawnerGuid = 0;
    std::uintptr_t ReplayCentralCoreSpawnerRegeneration::_getMassSaveSubsystem = 0;
    std::int32_t ReplayCentralCoreSpawnerRegeneration::_entityRegistrationsOffset = -1;
    std::int32_t ReplayCentralCoreSpawnerRegeneration::_executedSpawnerGuidsOffset = -1;

    /** Retains the ModLoader identity used to resolve the matched Client bindings. */
    ReplayCentralCoreSpawnerRegeneration::ReplayCentralCoreSpawnerRegeneration(IPluginSelf* self)
        : _self(self)
    {
    }

    /** Resolves the exact Client set-removal primitive and Mass save-owner fields. */
    bool ReplayCentralCoreSpawnerRegeneration::ResolveBindings(IPluginSelf* self,
        IPluginHookScanner* scanner)
    {
#ifdef MODLOADER_CLIENT_BUILD
        _removeExecutedSpawnerGuid = 0;
        _getMassSaveSubsystem = 0;
        _entityRegistrationsOffset = -1;
        _executedSpawnerGuidsOffset = -1;
        return ResolveNativeFunctions(self, scanner) && ResolveNativeFields(self, scanner);
#else
        (void)self;
        (void)scanner;
        return true;
#endif
    }

    /** Resolves the executable set operation and native subsystem accessor. */
    bool ReplayCentralCoreSpawnerRegeneration::ResolveNativeFunctions(IPluginSelf* self,
        IPluginHookScanner* scanner)
    {
#ifdef MODLOADER_CLIENT_BUILD
        _removeExecutedSpawnerGuid = ReplayNativeBindings::ResolveNativeAddress(scanner, self,
            "TSet<FGuid,DefaultKeyFuncs<FGuid,0>,FDefaultSetAllocator>::Remove",
            "48 89 5C 24 18 57 48 83 EC 20 8B 41 08 48 8B FA 48 8B D9 3B 41 34 0F 84 ?? ?? ?? ?? BA 10 00 00 00 48 8B CF E8 87 38 30 FA 4C 8B 43 40 48 8D 53 38 48 63 4B",
            PLUGIN_SCAN_FUNCTION_START);
        _getMassSaveSubsystem = ReplayNativeBindings::ResolveNativeAddress(scanner, self,
            "UWorld::GetSubsystem<UCrMassSaveSubsystem>",
            "48 89 5C 24 08 57 48 83 EC 20 48 8D B9 F0 09 00 00 E8 0A 4B EA FF 80 3D 95 02 FE 06 00 48 8B D8",
            PLUGIN_SCAN_FUNCTION_START);
        return _removeExecutedSpawnerGuid != 0 && _getMassSaveSubsystem != 0;
#else
        (void)self;
        (void)scanner;
        return false;
#endif
    }

    /** Resolves CL-130045 offsets for the live persistent registry and execution set. */
    bool ReplayCentralCoreSpawnerRegeneration::ResolveNativeFields(IPluginSelf* self,
        IPluginHookScanner* scanner)
    {
#ifdef MODLOADER_CLIENT_BUILD
        using EntityRegistry = SDK::TMap<SDK::FCrMassPersistentEntityID, SDK::FCrEntitySpawnData>;
        using ExecutedSet = SDK::TSet<SDK::FGuid>;
        const PluginFieldCandidate entityCandidate{ClientBuild, EntityRegistrationsCandidateOffset,
            sizeof(EntityRegistry), 0, nullptr};
        const PluginFieldCandidate executedCandidate{ClientBuild, ExecutedSpawnerGuidsCandidateOffset,
            sizeof(ExecutedSet), 0, nullptr};
        std::uint32_t entityRegistryResolvedSize = 0;
        std::uint32_t executedSetResolvedSize = 0;
        const bool entityRegistryResolved = ReplayNativeBindings::ResolveNativeField(scanner, self,
                "UCrMassSaveSubsystem::Entities", "UCrMassSaveSubsystem", "Entities",
                PLUGIN_FIELD_NATIVE, sizeof(EntityRegistry), EntityRegistrationsCandidateOffset,
                &entityCandidate, 1, &_entityRegistrationsOffset, &entityRegistryResolvedSize);
        const bool executedSetResolved = ReplayNativeBindings::ResolveNativeField(scanner, self,
                "UCrMassSaveSubsystem::ExecutedSpawnersGuids", "UCrMassSaveSubsystem",
                "ExecutedSpawnersGuids", PLUGIN_FIELD_NATIVE, sizeof(ExecutedSet),
                ExecutedSpawnerGuidsCandidateOffset, &executedCandidate, 1,
                &_executedSpawnerGuidsOffset, &executedSetResolvedSize);
        return entityRegistryResolved && executedSetResolved
            && entityRegistryResolvedSize == sizeof(EntityRegistry)
            && executedSetResolvedSize == sizeof(ExecutedSet);
#else
        (void)self;
        (void)scanner;
        return false;
#endif
    }

    /** Captures the live Core registration and executed-set states without mutation. */
    bool ReplayCentralCoreSpawnerRegeneration::Prepare(SDK::UWorld* world)
    {
#ifdef MODLOADER_CLIENT_BUILD
        _prepared = false;
        if (_self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
            || _self->hooks->Engine->IsGameThread == nullptr || !_self->hooks->Engine->IsGameThread()
            || world == nullptr || _getMassSaveSubsystem == 0 || _entityRegistrationsOffset < 0
            || _executedSpawnerGuidsOffset < 0)
        {
            return Fail("authoritative Client world, game thread, or native binding is unavailable");
        }

        using GetSaveSubsystem = SDK::UCrMassSaveSubsystem*(__fastcall*)(const SDK::UWorld*);
        _world = world;
        _saveSubsystem = reinterpret_cast<GetSaveSubsystem>(_getMassSaveSubsystem)(world);
        if (_saveSubsystem == nullptr)
        {
            return Fail("world Mass save subsystem is unavailable");
        }

        _entityRegistrations = reinterpret_cast<std::uint8_t*>(_saveSubsystem)
            + _entityRegistrationsOffset;
        _executedSpawnerGuids = reinterpret_cast<std::uint8_t*>(_saveSubsystem)
            + _executedSpawnerGuidsOffset;
        if (!ReadExecutedSnapshot(&_executedSnapshot, &_coreExecuted,
                &_entryTerminalExecuted, &_executedNativeCount)
            || !ReadCoreEntityRecords(&_coreEntityRecordCount, &_entityRegistryCount)
            || !ReadResidentCoreSpawners(&_residentCoreSpawnerCount))
        {
            return Fail("native executed, entity-registration, or resident-spawner snapshot failed");
        }

        return ValidateAdmissionState();
#else
        (void)world;
        return false;
#endif
    }

    /** Revalidates the world-thread context and all borrowed owner pointers. */
    bool ReplayCentralCoreSpawnerRegeneration::ValidateContext(SDK::UWorld* world) const
    {
#ifdef MODLOADER_CLIENT_BUILD
        if (!_prepared || world == nullptr || world != _world || _saveSubsystem == nullptr
            || _entityRegistrations == nullptr || _executedSpawnerGuids == nullptr
            || _self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
            || _self->hooks->Engine->IsGameThread == nullptr || !_self->hooks->Engine->IsGameThread())
        {
            return false;
        }

        using GetSaveSubsystem = SDK::UCrMassSaveSubsystem*(__fastcall*)(const SDK::UWorld*);
        return reinterpret_cast<GetSaveSubsystem>(_getMassSaveSubsystem)(world) == _saveSubsystem
            && reinterpret_cast<std::uint8_t*>(_saveSubsystem) + _entityRegistrationsOffset
                == _entityRegistrations
            && reinterpret_cast<std::uint8_t*>(_saveSubsystem) + _executedSpawnerGuidsOffset
                == _executedSpawnerGuids;
#else
        (void)world;
        return false;
#endif
    }

    /** Reads and sorts every authoritative executed GUID while identifying the two FE keys. */
    bool ReplayCentralCoreSpawnerRegeneration::ReadExecutedSnapshot(
        std::vector<GuidWords>* guids, bool* coreExecuted, bool* entryTerminalExecuted,
        std::int32_t* nativeCount) const
    {
#ifdef MODLOADER_CLIENT_BUILD
        if (guids == nullptr || coreExecuted == nullptr || entryTerminalExecuted == nullptr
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
        *coreExecuted = false;
        *entryTerminalExecuted = false;
        for (const SDK::FGuid& guid : *set)
        {
            const GuidWords words = ToWords(guid);
            guids->push_back(words);
            *coreExecuted = *coreExecuted || words == CentralCoreSpawnerWords;
            *entryTerminalExecuted = *entryTerminalExecuted || words == EntryTerminalSpawnerWords;
        }

        std::sort(guids->begin(), guids->end());
        return guids->size() == static_cast<std::size_t>(*nativeCount);
#else
        (void)guids;
        (void)coreExecuted;
        (void)entryTerminalExecuted;
        (void)nativeCount;
        return false;
#endif
    }

    /** Counts exact Central Core config records in the live ID-to-spawn-data registry. */
    bool ReplayCentralCoreSpawnerRegeneration::ReadCoreEntityRecords(
        std::size_t* recordCount, std::int32_t* nativeCount) const
    {
#ifdef MODLOADER_CLIENT_BUILD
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
            const UC::FString& path = entry.Value().EntityConfigDataPath;
            if (path.CStr() == nullptr || path.Num() <= 0)
            {
                return false;
            }
            *recordCount += IsCentralCoreConfigPath(path.CStr());
        }

        return visitedCount == *nativeCount && *recordCount <= 1;
#else
        (void)recordCount;
        (void)nativeCount;
        return false;
#endif
    }

    /** Detects the exact authored Core spawner in levels resident in the supplied world. */
    bool ReplayCentralCoreSpawnerRegeneration::ReadResidentCoreSpawners(
        std::size_t* residentCount) const
    {
#ifdef MODLOADER_CLIENT_BUILD
        if (residentCount == nullptr || _world == nullptr || _world->Levels.Num() <= 0)
        {
            return false;
        }

        *residentCount = 0;
        for (SDK::ULevel* level : _world->Levels)
        {
            if (level == nullptr || level->OwningWorld != _world)
            {
                return false;
            }
            for (SDK::AActor* actor : level->Actors)
            {
                if (actor == nullptr || actor->Class == nullptr
                    || !IsCoreSpawnerClass(actor->Class))
                {
                    continue;
                }
                const auto* spawner = static_cast<const SDK::AAuAPSimpleMassSpawner*>(actor);
                *residentCount += IsCentralCoreSpawnerGuid(spawner->Guid);
            }
        }

        return *residentCount <= 1;
#else
        (void)residentCount;
        return false;
#endif
    }

    /** Checks whether the resident actor's reflected class chain is the exact native spawner base. */
    bool ReplayCentralCoreSpawnerRegeneration::IsCoreSpawnerClass(const SDK::UStruct* actorClass)
    {
#ifdef MODLOADER_CLIENT_BUILD
        for (const SDK::UStruct* currentClass = actorClass; currentClass != nullptr;
            currentClass = currentClass->SuperStruct)
        {
            if (currentClass->GetName() == CentralCoreSpawnerClassName)
            {
                return true;
            }
        }
#else
        (void)actorClass;
#endif
        return false;
    }

    /** Validates the four executed/entity/residency states before allowing a reset commit. */
    bool ReplayCentralCoreSpawnerRegeneration::ValidateAdmissionState()
    {
#ifdef MODLOADER_CLIENT_BUILD
        const bool coreEntityPresent = _coreEntityRecordCount == 1;
        const bool requiresRearm = _coreExecuted && !coreEntityPresent;
        if (!_coreExecuted && coreEntityPresent)
        {
            return Fail("Core entity registration exists without its authored executed-spawner key");
        }
        if (requiresRearm && _residentCoreSpawnerCount != 0)
        {
            return Fail("Core spawner is resident after its executed gate suppressed creation");
        }

        _prepared = true;
        LOG_INFO("Replay: Central Core reset preflight GUID=2C18AEDC-4CC56626-391DF599-C2720697 executed=%s entity-records=%llu resident-authored-spawners=%llu action=%s EntryTerminal-preserved=%s executed-count=%d entity-registry-count=%d",
            _coreExecuted ? "yes" : "no",
            static_cast<unsigned long long>(_coreEntityRecordCount),
            static_cast<unsigned long long>(_residentCoreSpawnerCount),
            requiresRearm ? "remove-core-guid" : "preserve-native-state",
            _entryTerminalExecuted ? "yes" : "no", _executedNativeCount, _entityRegistryCount);
        return true;
#else
        return false;
#endif
    }

    /** Removes only the authored Core GUID and verifies every unrelated key remains. */
    bool ReplayCentralCoreSpawnerRegeneration::Commit(SDK::UWorld* world)
    {
#ifdef MODLOADER_CLIENT_BUILD
        if (!ValidateContext(world))
        {
            _prepared = false;
            return Fail("world or borrowed native save-owner state changed before commit");
        }

        if (!VerifyPreparedSnapshot())
        {
            _prepared = false;
            return Fail("native Core admission snapshot changed before coordinated commit");
        }

        const bool coreEntityPresent = _coreEntityRecordCount == 1;
        if (_coreExecuted && !coreEntityPresent)
        {
            if (_residentCoreSpawnerCount != 0 || _removeExecutedSpawnerGuid == 0)
            {
                _prepared = false;
                return Fail("Core spawner cannot be rearmed while resident or native removal is unavailable");
            }
            if (RemoveCoreExecutedGuid() != 1)
            {
                _prepared = false;
                return Fail("native TSet removal did not remove exactly the Central Core GUID");
            }
        }

        const bool postconditionVerified = VerifyPostCommit();
        _prepared = false;
        return postconditionVerified;
#else
        (void)world;
        return false;
#endif
    }

    /** Verifies every authoritative native state value still matches preflight. */
    bool ReplayCentralCoreSpawnerRegeneration::VerifyPreparedSnapshot() const
    {
#ifdef MODLOADER_CLIENT_BUILD
        std::vector<GuidWords> currentGuids;
        bool coreExecuted = false;
        bool entryTerminalExecuted = false;
        std::int32_t executedCount = 0;
        std::size_t coreEntityRecords = 0;
        std::int32_t registryCount = 0;
        std::size_t residentSpawners = 0;
        return ReadExecutedSnapshot(&currentGuids, &coreExecuted, &entryTerminalExecuted,
                &executedCount)
            && ReadCoreEntityRecords(&coreEntityRecords, &registryCount)
            && ReadResidentCoreSpawners(&residentSpawners)
            && currentGuids == _executedSnapshot && coreExecuted == _coreExecuted
            && entryTerminalExecuted == _entryTerminalExecuted
            && executedCount == _executedNativeCount && registryCount == _entityRegistryCount
            && coreEntityRecords == _coreEntityRecordCount
            && residentSpawners == _residentCoreSpawnerCount;
#else
        return false;
#endif
    }

    /** Calls the matched native TSet specialization with the engine-owned set and exact FE GUID. */
    std::int32_t ReplayCentralCoreSpawnerRegeneration::RemoveCoreExecutedGuid() const
    {
#ifdef MODLOADER_CLIENT_BUILD
        using RemoveGuid = std::int32_t(__fastcall*)(void*, const SDK::FGuid&);
        const SDK::FGuid guid = CentralCoreSpawnerGuid();
        return reinterpret_cast<RemoveGuid>(_removeExecutedSpawnerGuid)(
            _executedSpawnerGuids, guid);
#else
        return 0;
#endif
    }

    /** Verifies target removal, all unrelated set keys, entity absence, and Entry Terminal preservation. */
    bool ReplayCentralCoreSpawnerRegeneration::VerifyPostCommit() const
    {
#ifdef MODLOADER_CLIENT_BUILD
        std::vector<GuidWords> after;
        bool coreExecutedAfter = false;
        bool entryTerminalExecutedAfter = false;
        std::int32_t executedCountAfter = 0;
        std::size_t coreEntityRecordsAfter = 0;
        std::int32_t registryCountAfter = 0;
        std::size_t residentSpawnersAfter = 0;
        if (!ReadExecutedSnapshot(&after, &coreExecutedAfter, &entryTerminalExecutedAfter,
                &executedCountAfter)
            || !ReadCoreEntityRecords(&coreEntityRecordsAfter, &registryCountAfter)
            || !ReadResidentCoreSpawners(&residentSpawnersAfter))
        {
            return Fail("native postcondition snapshot could not be read");
        }

        std::vector<GuidWords> expected = _executedSnapshot;
        if (_coreExecuted && _coreEntityRecordCount == 0)
        {
            std::erase(expected, CentralCoreSpawnerWords);
        }
        const bool verified = after == expected
            && coreExecutedAfter == (_coreExecuted && _coreEntityRecordCount == 1)
            && entryTerminalExecutedAfter == _entryTerminalExecuted
            && executedCountAfter == static_cast<std::int32_t>(expected.size())
            && registryCountAfter == _entityRegistryCount
            && coreEntityRecordsAfter == _coreEntityRecordCount
            && residentSpawnersAfter == _residentCoreSpawnerCount;
        LOG_INFO("Replay: Central Core native rearm postcondition verified=%s core-guid-present=%s EntryTerminal-preserved=%s unrelated-executed-keys-preserved=%s executed-count=%d->%d entity-records=%llu resident-spawners=%llu",
            verified ? "yes" : "no", coreExecutedAfter ? "yes" : "no",
            entryTerminalExecutedAfter == _entryTerminalExecuted ? "yes" : "no",
            verified ? "yes" : "no", _executedNativeCount, executedCountAfter,
            static_cast<unsigned long long>(coreEntityRecordsAfter),
            static_cast<unsigned long long>(residentSpawnersAfter));
        return verified || Fail("native Core rearm postcondition differs from the prepared snapshot");
#else
        return false;
#endif
    }

    /** Returns whether the serialized config path names the exact authored FE1 device config. */
    bool ReplayCentralCoreSpawnerRegeneration::IsCentralCoreConfigPath(const wchar_t* path)
    {
#ifdef MODLOADER_CLIENT_BUILD
        return path != nullptr && std::wcscmp(path, CentralCoreConfigPath) == 0;
#else
        (void)path;
        return false;
#endif
    }

    /** Compares one native FGuid with the exact authored spawner identity. */
    bool ReplayCentralCoreSpawnerRegeneration::IsCentralCoreSpawnerGuid(const SDK::FGuid& guid)
    {
#ifdef MODLOADER_CLIENT_BUILD
        return ToWords(guid) == CentralCoreSpawnerWords;
#else
        (void)guid;
        return false;
#endif
    }

    /** Compares a native GUID to a captured four-word identity. */
    ReplayCentralCoreSpawnerRegeneration::GuidWords
    ReplayCentralCoreSpawnerRegeneration::ToWords(const SDK::FGuid& guid)
    {
#ifdef MODLOADER_CLIENT_BUILD
        return {static_cast<std::uint32_t>(guid.A), static_cast<std::uint32_t>(guid.B),
            static_cast<std::uint32_t>(guid.C), static_cast<std::uint32_t>(guid.D)};
#else
        (void)guid;
        return {};
#endif
    }

#ifdef MODLOADER_CLIENT_BUILD
    /** Creates the exact authored spawner GUID without a global object lookup. */
    SDK::FGuid ReplayCentralCoreSpawnerRegeneration::CentralCoreSpawnerGuid()
    {
        SDK::FGuid guid{};
        guid.A = static_cast<std::int32_t>(CentralCoreSpawnerWords[0]);
        guid.B = static_cast<std::int32_t>(CentralCoreSpawnerWords[1]);
        guid.C = static_cast<std::int32_t>(CentralCoreSpawnerWords[2]);
        guid.D = static_cast<std::int32_t>(CentralCoreSpawnerWords[3]);
        return guid;
    }
#endif

    /** Stops the coordinated reset and records the exact failed admission or mutation stage. */
    bool ReplayCentralCoreSpawnerRegeneration::Fail(const char* reason) const
    {
        LOG_WARN("Replay: Central Core spawner regeneration denied; reason=%s", reason);
        return false;
    }
}
