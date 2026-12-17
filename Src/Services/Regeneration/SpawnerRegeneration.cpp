/** Implements native selected-spawner inspection, admission and verified removal. */
#include "SpawnerRegeneration.h"

#include <algorithm>
#include <type_traits>
#include <cstring>
#include <string>

#include "Native/NativeApi.h"
#include "Services/Facility/FacilityInspection.h"
#include "plugin_helpers.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#include "MassEntity_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))

namespace Replay
{
namespace
{
    static_assert(sizeof(SDK::FMassEntityHandle) == 8);
    using CrAISpawnRequestMap = SDK::TMap<SDK::FCrAISpawnRequestHandle, SDK::FCrAISpawnRequestData>;
}

SpawnerRegeneration::SpawnerRegeneration(IPluginSelf* self, SpawnerResetSelection selection)
    : _self(self), _selection(selection)
{
}

/** Drops staged handles without affecting the native Mass owner. */
SpawnerRegeneration::~SpawnerRegeneration() = default;

/** Captures the authoritative subsystem and all target/preservation values for this batch. */
bool SpawnerRegeneration::PrepareSpawnerBatch(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem** subsystem, void** finishedSpawnerGuids,
    std::size_t* matchingBefore,
    std::vector<std::array<std::uint32_t, 4>>* selectedGuids,
    std::vector<std::array<std::uint32_t, 4>>* preservedGuids,
    bool disableCommonAliens)
{
    if (subsystem == nullptr || finishedSpawnerGuids == nullptr || matchingBefore == nullptr
        || selectedGuids == nullptr || preservedGuids == nullptr)
    {
        LOG_WARN("Replay: reset preflight denied, required output or subsystem owner is unavailable");
        return false;
    }

    *subsystem = Replay::NativeApi::Functions().GetMassEnemySpawnSubsystem(world);
    if (*subsystem == nullptr || !ReadFinishedSpawnerGuids(*subsystem, finishedSpawnerGuids)
        || !CaptureFinishedGuidBatch(*finishedSpawnerGuids, matchingBefore,
            selectedGuids, preservedGuids, disableCommonAliens))
    {
        LOG_WARN("Replay: reset preflight denied, authoritative live finished set layout or snapshot unavailable");
        return false;
    }

    LOG_INFO("Replay: selected spawner catalog entries = %llu, live finished records, before = %llu",
        static_cast<unsigned long long>(_selection.AuthoredGuidCount),
        static_cast<unsigned long long>(*matchingBefore));
#ifdef _DEBUG
    LOG_INFO("Replay: selected reset targets = %llu, Debug, DisableCommonAliens = %s",
        static_cast<unsigned long long>(selectedGuids->size()),
        disableCommonAliens ? "on" : "off");
#else
    LOG_INFO("Replay: selected reset targets = %llu, Debug specific suppression is compiled out",
        static_cast<unsigned long long>(selectedGuids->size()));
#endif
    return true;
}

/** Stages a nonresident selected batch with no outstanding requests or active encounters. */
bool SpawnerRegeneration::PreflightSpawnerBatch(SDK::UWorld* world,
    std::size_t matchingFinishedRecords,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    bool retireCompletedSpawners)
{
    if (!CanInspectSpawnerBatch(world, matchingFinishedRecords, selectedGuids)
        || !ConfirmNoResidentCatalogActors(world, selectedGuids)
        || !PrepareNativeSpawnerWork(world, selectedGuids, retireCompletedSpawners))
    {
        return false;
    }

    LOG_INFO("Replay: unloaded selected spawner reset preflight passed, finished records = %llu",
        static_cast<unsigned long long>(matchingFinishedRecords));
    return true;
}

/** Removes one coordinated target batch and verifies all selected and preserved records. */
bool SpawnerRegeneration::ApplyFinishedSpawnerReset(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
    bool globalActiveBefore, int32_t radiationBefore)
{
    if (world == nullptr || world != FacilityInspection::CurrentWorld(_self) || subsystem == nullptr)
    {
        LOG_WARN("Replay: reset preflight denied, world or native subsystem owner changed");
        return false;
    }

    if (!RetirePreparedSpawners(world, selectedGuids))
    {
        return false;
    }

    LOG_INFO("Replay: invoking native per GUID unregister batch on the authoritative world, targets = %llu",
        static_cast<unsigned long long>(selectedGuids.size()));
    std::size_t removed = 0;
    for (const auto& words : selectedGuids)
    {
        SDK::FGuid guid{};
        guid.A = static_cast<std::int32_t>(words[0]);
        guid.B = static_cast<std::int32_t>(words[1]);
        guid.C = static_cast<std::int32_t>(words[2]);
        guid.D = static_cast<std::int32_t>(words[3]);
        if (!Replay::NativeApi::Functions().UnregisterExecutedSpawnerGuid(subsystem, guid))
        {
            break;
        }
        ++removed;
    }

    return VerifyFinishedSpawnerReset(world, finishedSpawnerGuids, selectedGuids,
        preservedGuids, removed, globalActiveBefore, radiationBefore);
}

/** Resolves the selected world's live finished set through the verified +0x90 member row. */
bool SpawnerRegeneration::ReadFinishedSpawnerGuids(SDK::UMassEnemySpawnSubsystem* subsystem,
    void** finishedSpawnerGuids)
{
    if (subsystem == nullptr || finishedSpawnerGuids == nullptr)
    {
        return false;
    }

    *finishedSpawnerGuids = reinterpret_cast<std::uint8_t*>(subsystem)
        + Replay::NativeApi::Functions().LiveFinishedSpawnerGuids.Offset;
    return true;
}

/** Counts a copied GUID list that remains present in the authoritative live set. */
std::size_t SpawnerRegeneration::CountGuidSnapshot(const void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& guids)
{
    if (finishedSpawnerGuids == nullptr)
    {
        return 0;
    }

    const auto* liveSet = static_cast<const SDK::TSet<SDK::FGuid>*>(finishedSpawnerGuids);
    std::size_t count = 0;
    for (const auto& words : guids)
    {
        for (const SDK::FGuid& liveGuid : *liveSet)
        {
            if (static_cast<std::uint32_t>(liveGuid.A) == words[0]
                && static_cast<std::uint32_t>(liveGuid.B) == words[1]
                && static_cast<std::uint32_t>(liveGuid.C) == words[2]
                && static_cast<std::uint32_t>(liveGuid.D) == words[3])
            {
                ++count;
                break;
            }
        }
    }

    return count;
}

/** Checks selected registrations and handle validity in the live handler map. */
bool SpawnerRegeneration::InspectRegisteredSpawnerEntities(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    std::size_t* validSpawnerEntities, std::size_t* invalidSpawnerHandles)
{
    if (validSpawnerEntities == nullptr || invalidSpawnerHandles == nullptr)
    {
        return false;
    }

    void* spawners = nullptr;
    void* entityManager = nullptr;
    if (!ReadLiveSpawnerMap(world, &spawners)
        || !ReadWorldMassEntityManager(world, &entityManager))
    {
        return false;
    }

    CountSelectedSpawnerEntityStates(spawners, entityManager, selectedGuids,
        validSpawnerEntities, invalidSpawnerHandles);
    return true;
}

/** Inspects selected GUID ownership in the authoritative, non-consuming request set. */
bool SpawnerRegeneration::InspectPendingSpawnRequests(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    std::size_t* pendingSelectedRequests)
{
    if (pendingSelectedRequests == nullptr)
    {
        return false;
    }

    void* requestSet = nullptr;
    if (!ReadLiveSpawnRequestSet(world, &requestSet))
    {
        return false;
    }

    *pendingSelectedRequests = CountPendingSelectedRequests(requestSet, selectedGuids);
    return true;
}

/** Reads the manager pointer from the validated world Mass entity subsystem field. */
bool SpawnerRegeneration::ReadWorldMassEntityManager(SDK::UWorld* world,
    void** entityManager)
{
    if (world == nullptr || entityManager == nullptr)
    {
        return false;
    }

    SDK::UMassEntitySubsystem* subsystem = Replay::NativeApi::Functions().GetMassEntitySubsystem(world);
    if (subsystem == nullptr)
    {
        return false;
    }

    const auto* managerField = reinterpret_cast<const void*>(
        reinterpret_cast<const std::uint8_t*>(subsystem) + Replay::NativeApi::Functions().MassEntityManager.Offset);
    *entityManager = *static_cast<void* const*>(managerField);
    return *entityManager != nullptr;
}

/** Captures selected catalog targets and every finished identity the batch must preserve. */
bool SpawnerRegeneration::CaptureFinishedGuidBatch(const void* finishedSpawnerGuids,
    std::size_t* matchingBefore,
    std::vector<std::array<std::uint32_t, 4>>* selectedGuids,
    std::vector<std::array<std::uint32_t, 4>>* preservedGuids,
    bool disableCommonAliens)
{
    if (finishedSpawnerGuids == nullptr || matchingBefore == nullptr
        || selectedGuids == nullptr || preservedGuids == nullptr)
    {
        return false;
    }

    *matchingBefore = CountFinishedCatalogGuids(finishedSpawnerGuids, disableCommonAliens);
    *preservedGuids = SnapshotPreservedFinishedGuids(finishedSpawnerGuids,
        disableCommonAliens);
    const auto* liveSet = static_cast<const SDK::TSet<SDK::FGuid>*>(finishedSpawnerGuids);
    for (const SDK::FGuid& guid : *liveSet)
    {
        const std::array<std::uint32_t, 4> words{
            static_cast<std::uint32_t>(guid.A), static_cast<std::uint32_t>(guid.B),
            static_cast<std::uint32_t>(guid.C), static_cast<std::uint32_t>(guid.D)};
        if (_selection.ShouldResetFinishedGuid(words[0], words[1], words[2], words[3],
            disableCommonAliens))
        {
            selectedGuids->push_back(words);
        }
    }

    return selectedGuids->size() == *matchingBefore;
}

/** Counts reset-selected identities in the authoritative live set. */
std::size_t SpawnerRegeneration::CountFinishedCatalogGuids(const void* finishedSpawnerGuids,
    bool disableCommonAliens)
{
    if (finishedSpawnerGuids == nullptr)
    {
        return 0;
    }

    const auto* liveSet = static_cast<const SDK::TSet<SDK::FGuid>*>(finishedSpawnerGuids);
    std::size_t count = 0;
    for (const SDK::FGuid& guid : *liveSet)
    {
        if (_selection.ShouldResetFinishedGuid(static_cast<std::uint32_t>(guid.A),
            static_cast<std::uint32_t>(guid.B), static_cast<std::uint32_t>(guid.C),
            static_cast<std::uint32_t>(guid.D), disableCommonAliens))
        {
            ++count;
        }
    }

    return count;
}

/** Requires all selected actors to be absent from their currently resident facility cells. */
bool SpawnerRegeneration::ConfirmNoResidentCatalogActors(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids)
{
    std::size_t residentCatalogActors = 0;
    if (!InspectCatalogActorResidency(world, selectedGuids, &residentCatalogActors))
    {
        LOG_WARN("Replay: reset preflight denied, resident ULevel::Actors relationships were not inspectable");
        return false;
    }

    if (residentCatalogActors != 0)
    {
        LOG_WARN("Replay: reset preflight denied, selected catalog actors remain resident = %llu",
            static_cast<unsigned long long>(residentCatalogActors));
        return false;
    }

    LOG_INFO("Replay: current catalog cell residency check passed, selected resident actors = 0");
    return true;
}

/** Inspects pending requests independently of the selected handler disposition. */
bool SpawnerRegeneration::PrepareNativeSpawnerWork(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    bool retireCompletedSpawners)
{
    _retainedSpawnerHandles.clear();
    std::size_t pendingSelectedRequests = 0;
    if (!InspectPendingSpawnRequests(world, selectedGuids, &pendingSelectedRequests))
    {
        LOG_WARN("Replay: reset preflight denied, authoritative spawn request set could not be inspected");
        return false;
    }

    LOG_INFO("Replay: selected pending spawn requests = %llu",
        static_cast<unsigned long long>(pendingSelectedRequests));
    if (pendingSelectedRequests != 0)
    {
        LOG_WARN("Replay: reset preflight denied, selected native spawn requests remain");
        return false;
    }

    if (retireCompletedSpawners)
    {
        return PrepareCompletedSpawnerRetirement(world, selectedGuids);
    }

    std::size_t valid = 0;
    std::size_t stale = 0;
    return InspectRegisteredSpawnerEntities(world, selectedGuids, &valid, &stale)
        && valid == 0 && stale == 0;
}

/** Joins each selected handler GUID to its finished fragment and native active-AI count. */
bool SpawnerRegeneration::PrepareCompletedSpawnerRetirement(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids)
{
    return PrepareSpawnerRetirement(world, selectedGuids, true);
}

/** Stages exact spawner fragments with no active AI, optionally requiring completion. */
bool SpawnerRegeneration::PrepareSpawnerRetirement(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    bool requireFinishedFlag)
{
    const auto& api = NativeApi::Functions();
    auto* handler = api.GetMassEnemyAiHandlerSubsystem(world);
    void* manager = nullptr;
    const auto* fragmentType = api.EnemySpawnerFragmentType();
    if (handler == nullptr || fragmentType == nullptr || !ReadWorldMassEntityManager(world, &manager))
    {
        return false;
    }

    using SpawnerMap = SDK::TMap<SDK::FGuid, SDK::FMassEntityHandle>;
    const auto& spawners = *reinterpret_cast<const SpawnerMap*>(
        reinterpret_cast<const std::uint8_t*>(handler) + api.HandlerSpawners.Offset);
    std::size_t activeAiOwners = 0;
    for (const auto& entry : spawners)
    {
        const auto& guid = entry.Key();
        const std::array<std::uint32_t, 4> words{static_cast<std::uint32_t>(guid.A),
            static_cast<std::uint32_t>(guid.B), static_cast<std::uint32_t>(guid.C),
            static_cast<std::uint32_t>(guid.D)};
        if (std::find(selectedGuids.begin(), selectedGuids.end(), words) == selectedGuids.end())
        {
            continue;
        }

        const auto handle = entry.Value();
        const auto* fragment = api.IsMassEntityValid(manager, handle)
            ? static_cast<const std::uint8_t*>(api.FoundableFragment(manager, handle, fragmentType))
            : nullptr;
        const int32_t activeAiCount = fragment == nullptr
            ? -1 : api.GetSpawnerActiveAiCount(handler, guid);
        const auto finishedFlagOffset = static_cast<std::uint32_t>(api.SpawnerFinishedFlag.Offset);
        const bool finishedFlagInBounds = api.SpawnerFinishedFlag.Offset >= 0
            && api.SpawnerFinishedFlag.Size == sizeof(bool)
            && api.SpawnerFragmentSize != 0
            && finishedFlagOffset <= api.SpawnerFragmentSize
            && api.SpawnerFinishedFlag.Size <= api.SpawnerFragmentSize - finishedFlagOffset;
        if (fragment == nullptr || std::memcmp(fragment, &guid, sizeof(guid)) != 0
            || (requireFinishedFlag && (!finishedFlagInBounds || fragment[finishedFlagOffset] == 0))
            || activeAiCount < 0 || activeAiCount != 0)
        {
            LOG_WARN("Replay: selected retained spawner is stale, mismatched, unfinished where required, or active AI count is nonzero or unknown, activeAiCount = %d",
                activeAiCount);
            return false;
        }
        activeAiOwners += static_cast<std::size_t>(activeAiCount);
        _retainedSpawnerHandles.push_back(handle);
    }

    LOG_INFO("Replay: selected Mass spawners staged for retirement = %zu, activeAI = %llu, finishedRequired = %s",
        _retainedSpawnerHandles.size(), static_cast<unsigned long long>(activeAiOwners),
        requireFinishedFlag ? "yes" : "no");
    return true;
}

/** Checks pending work and stages inactive selected owners without changing native state. */
bool SpawnerRegeneration::PreflightInactiveSpawnerRetirement(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids)
{
    std::size_t pendingSelectedRequests = 0;
    if (!InspectPendingSpawnRequests(world, selectedGuids, &pendingSelectedRequests)
        || pendingSelectedRequests != 0)
    {
        LOG_WARN("Replay: timeline owned spawner retirement preflight denied, selected pending requests = %llu",
            static_cast<unsigned long long>(pendingSelectedRequests));
        return false;
    }

    if (!PrepareSpawnerRetirement(world, selectedGuids, false))
    {
        return false;
    }

    LOG_INFO("Replay: timeline owned spawner retirement preflight admitted selectedPendingRequests = 0");
    return true;
}

/** Retires inactive selected owners through Mass and verifies handle and observer cleanup. */
bool SpawnerRegeneration::RetireInactiveSpawnerBatch(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids)
{
    if (!PreflightInactiveSpawnerRetirement(world, selectedGuids))
    {
        return false;
    }

    return RetirePreparedSpawners(world, selectedGuids);
}

/** Performs synchronous post-tick destruction and checks native handle and observer retirement. */
bool SpawnerRegeneration::RetirePreparedSpawners(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids)
{
    if (_retainedSpawnerHandles.empty())
    {
        return true;
    }

    void* manager = nullptr;
    if (!ReadWorldMassEntityManager(world, &manager))
    {
        return false;
    }

    const auto& api = NativeApi::Functions();
#ifdef _DEBUG
    LOG_INFO("Replay: native selected Mass destruction entering handles = %zu", _retainedSpawnerHandles.size());
#endif
    api.BatchDestroyMassEntities(manager,
        {_retainedSpawnerHandles.data(), static_cast<std::int32_t>(_retainedSpawnerHandles.size())});
#ifdef _DEBUG
    LOG_INFO("Replay: native selected Mass destruction returned");
#endif
    const bool anyHandleSurvives = std::ranges::any_of(_retainedSpawnerHandles,
        [&](const SDK::FMassEntityHandle& handle) { return api.IsMassEntityValid(manager, handle); });
    std::size_t valid = 0;
    std::size_t stale = 0;
    const bool observerRetired = InspectRegisteredSpawnerEntities(world, selectedGuids, &valid, &stale)
        && valid == 0 && stale == 0;
    if (anyHandleSurvives || !observerRetired)
    {
        LOG_ERROR("Replay: native Mass retirement did not release all selected handles and registrations");
        return false;
    }

    LOG_INFO("Replay: native Mass retirement verified handles = %zu", _retainedSpawnerHandles.size());
    _retainedSpawnerHandles.clear();
    return true;
}

/** Validates the current authoritative game-thread and finished-set snapshot gates. */
bool SpawnerRegeneration::CanInspectSpawnerBatch(SDK::UWorld* world,
    std::size_t matchingFinishedRecords,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids)
{
    if (world == nullptr || world != FacilityInspection::CurrentWorld(_self)
        || _self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
        || _self->hooks->Engine->IsGameThread == nullptr || !_self->hooks->Engine->IsGameThread())
    {
        LOG_WARN("Replay: reset preflight denied, current authoritative game thread world check failed");
        return false;
    }

    if (selectedGuids.size() != matchingFinishedRecords)
    {
        LOG_WARN("Replay: reset preflight denied, live finished record target count is inconsistent");
        return false;
    }

    return true;
}

/** Resolves the selected world's opaque request set through matched native layout. */
bool SpawnerRegeneration::ReadLiveSpawnRequestSet(SDK::UWorld* world, void** requestSet)
{
    if (world == nullptr || requestSet == nullptr)
    {
        return false;
    }

    SDK::UCrAISpawnRequestSubsystem* subsystem = Replay::NativeApi::Functions().GetCrAISpawnRequestSubsystem(world);
    if (subsystem == nullptr)
    {
        return false;
    }

    *requestSet = reinterpret_cast<std::uint8_t*>(subsystem) + Replay::NativeApi::Functions().SpawnRequests.Offset;
    return true;
}

/** Counts selected spawner GUIDs without consuming or changing queued requests. */
std::size_t SpawnerRegeneration::CountPendingSelectedRequests(const void* requestSet,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids)
{
    if (requestSet == nullptr)
    {
        return 0;
    }

    const auto* requests = static_cast<const CrAISpawnRequestMap*>(requestSet);
    std::size_t count = 0;
    for (const auto& request : *requests)
    {
        const auto& spawnerGuid = REPLAY_MAPPED_VALUE(SpawnRequestGuid, &request.Value(),
            decltype(SDK::FCrAISpawnRequestData::SpawnerGuid));
        const std::array<std::uint32_t, 4> words{
            static_cast<std::uint32_t>(spawnerGuid.A),
            static_cast<std::uint32_t>(spawnerGuid.B),
            static_cast<std::uint32_t>(spawnerGuid.C),
            static_cast<std::uint32_t>(spawnerGuid.D)
        };
        if (std::find(selectedGuids.begin(), selectedGuids.end(), words) != selectedGuids.end())
        {
            ++count;
        }
    }

    return count;
}

/** Resolves the handler map instance directly from the supplied authoritative world. */
bool SpawnerRegeneration::ReadLiveSpawnerMap(SDK::UWorld* world, void** spawners)
{
    if (world == nullptr || spawners == nullptr)
    {
        return false;
    }

    SDK::UMassEnemyAiHandlerSubsystem* handlerSubsystem =
        Replay::NativeApi::Functions().GetMassEnemyAiHandlerSubsystem(world);
    if (handlerSubsystem == nullptr)
    {
        return false;
    }

    *spawners = reinterpret_cast<std::uint8_t*>(handlerSubsystem)
        + Replay::NativeApi::Functions().HandlerSpawners.Offset;
    return true;
}

/** Counts selected handler entries and validates each mapped Mass handle. */
void SpawnerRegeneration::CountSelectedSpawnerEntityStates(const void* spawners,
    void* entityManager, const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    std::size_t* validSpawnerEntities, std::size_t* invalidSpawnerHandles)
{
    const auto* liveSpawners = static_cast<const SDK::TMap<SDK::FGuid,
        SDK::FMassEntityHandle>*>(spawners);
    *validSpawnerEntities = 0;
    *invalidSpawnerHandles = 0;
    for (const auto& entry : *liveSpawners)
    {
        const std::array<std::uint32_t, 4> words{
            static_cast<std::uint32_t>(entry.Key().A), static_cast<std::uint32_t>(entry.Key().B),
            static_cast<std::uint32_t>(entry.Key().C), static_cast<std::uint32_t>(entry.Key().D)};
        if (std::find(selectedGuids.begin(), selectedGuids.end(), words) == selectedGuids.end())
        {
            continue;
        }

        if (Replay::NativeApi::Functions().IsMassEntityValid(entityManager, entry.Value()))
        {
            ++*validSpawnerEntities;
        }
        else
        {
            ++*invalidSpawnerHandles;
        }
    }
}

/** Inspects SDK-validated ULevel::Actors only in the authoritative world's loaded levels. */
bool SpawnerRegeneration::InspectCatalogActorResidency(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    std::size_t* residentCatalogActors)
{
    if (world == nullptr || residentCatalogActors == nullptr || (*NativeApi::Functions().Mapped.WorldLevels.In(world)).Num() == 0)
    {
        return false;
    }

    *residentCatalogActors = 0;
    for (SDK::ULevel* level : (*NativeApi::Functions().Mapped.WorldLevels.In(world)))
    {
        std::string packageName;
        if (!Replay::FacilityInspection::GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        if (!_selection.IsResidentCell(packageName))
        {
            continue;
        }

        const auto* actors = NativeApi::Functions().LevelActorsField.In(level);
        if (actors == nullptr || !InspectOneResidentLevelActors(actors, selectedGuids,
            residentCatalogActors))
        {
            return false;
        }
    }

    return true;
}

/** Counts selected native SpawnerGuid values in one level's validated actor array. */
bool SpawnerRegeneration::InspectOneResidentLevelActors(const UC::TArray<SDK::AActor*>* actors,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    std::size_t* residentCatalogActors)
{
    if (actors == nullptr || residentCatalogActors == nullptr)
    {
        return false;
    }

    for (int32_t index = 0; index < actors->Num(); ++index)
    {
        SDK::AActor* actor = actors->operator[](index);
        if (!Replay::FacilityInspection::IsActorClass(actor, "CrAISpawner"))
        {
            continue;
        }

        SDK::FGuid spawnerGuid{};
        if (!Replay::FacilityInspection::ReadSpawnerGuid(static_cast<SDK::ACrAISpawner*>(actor), &spawnerGuid))
        {
            return false;
        }

        const std::array<std::uint32_t, 4> words{
            static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
            static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
        if (std::find(selectedGuids.begin(), selectedGuids.end(), words) != selectedGuids.end())
        {
            ++*residentCatalogActors;
        }
    }

    return true;
}

/** Captures all live finished identities not selected for same-batch removal. */
std::vector<std::array<std::uint32_t, 4>> SpawnerRegeneration::SnapshotPreservedFinishedGuids(
    const void* finishedSpawnerGuids, bool disableCommonAliens)
{
    std::vector<std::array<std::uint32_t, 4>> preservedGuids;
    if (finishedSpawnerGuids == nullptr)
    {
        return preservedGuids;
    }

    const auto* liveSet = static_cast<const SDK::TSet<SDK::FGuid>*>(finishedSpawnerGuids);
    for (const SDK::FGuid& guid : *liveSet)
    {
        const std::array<std::uint32_t, 4> words{
            static_cast<std::uint32_t>(guid.A), static_cast<std::uint32_t>(guid.B),
            static_cast<std::uint32_t>(guid.C), static_cast<std::uint32_t>(guid.D)};
        if (!_selection.ShouldResetFinishedGuid(words[0], words[1], words[2], words[3],
            disableCommonAliens))
        {
            preservedGuids.push_back(words);
        }
    }

    return preservedGuids;
}

/** Verifies the coordinated removal without consulting saved-data copies. */
bool SpawnerRegeneration::VerifyFinishedSpawnerReset(SDK::UWorld* world,
    void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
    std::size_t removed, bool globalActiveBefore, int32_t radiationBefore)
{
    const std::size_t matchingRemaining = CountGuidSnapshot(finishedSpawnerGuids, selectedGuids);
    const auto* liveSet = static_cast<const SDK::TSet<SDK::FGuid>*>(finishedSpawnerGuids);
    const bool preservedUnchanged = CountGuidSnapshot(finishedSpawnerGuids, preservedGuids)
        == preservedGuids.size() && liveSet->Num() == preservedGuids.size();
    bool globalActiveAfter = false;
    const bool completionKnown = _selection.ReadCompletion(
        static_cast<SDK::ACrGameStateBase*>((*NativeApi::Functions().Mapped.WorldGameState.In(world))), &globalActiveAfter);
    auto* gameState = static_cast<SDK::ACrGameStateBase*>(
        (*NativeApi::Functions().Mapped.WorldGameState.In(world)));
    auto* mapMenuHelper = gameState != nullptr
        ? REPLAY_MAPPED_VALUE(MapMenuDataReplicationHelper, gameState,
            SDK::ACrMapMenuDataReplicationHelper*) : nullptr;
    const int32_t radiationAfter = mapMenuHelper != nullptr
        ? REPLAY_MAPPED_VALUE(RadiationLevel, mapMenuHelper,
            decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated))
        : -1;
    LOG_INFO("Replay: native reset invocation complete, selected = %llu, removed = %llu, remaining = %llu, preservedFinishedRecords = %llu, unchanged = %s, forgottenEngineActiveBeforeAfter = %s/%s, radiationBeforeAfter = %d/%d",
        static_cast<unsigned long long>(selectedGuids.size()), static_cast<unsigned long long>(removed),
        static_cast<unsigned long long>(matchingRemaining),
        static_cast<unsigned long long>(preservedGuids.size()), preservedUnchanged ? "yes" : "no",
        globalActiveBefore ? "Active" : "not Active",
        completionKnown && globalActiveAfter ? "Active" : "changed/unknown",
        radiationBefore, radiationAfter);
    return removed == selectedGuids.size() && matchingRemaining == 0 && preservedUnchanged
        && completionKnown && globalActiveBefore && globalActiveAfter
        && radiationBefore >= 0 && radiationBefore == radiationAfter;
}
}
