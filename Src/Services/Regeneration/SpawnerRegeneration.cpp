/** Implements native ordinary-spawner inspection, admission and verified removal. */
#include "SpawnerRegeneration.h"

#include <algorithm>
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

namespace Replay
{
#ifdef MODLOADER_CLIENT_BUILD
namespace
{
    using CrAISpawnRequestSet = SDK::TSet<UC::TPair<SDK::FCrAISpawnRequestHandle,
        SDK::FCrAISpawnRequestData>>;
}
#endif

SpawnerRegeneration::SpawnerRegeneration(IPluginSelf* self, SpawnerResetSelection selection)
    : _self(self), _selection(selection)
{
}

/** Captures the authoritative subsystem and all target/preservation values for this batch. */
bool SpawnerRegeneration::PrepareOrdinarySpawnerBatch(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem** subsystem, void** finishedSpawnerGuids,
    std::size_t* matchingBefore,
    std::vector<std::array<std::uint32_t, 4>>* selectedGuids,
    std::vector<std::array<std::uint32_t, 4>>* preservedGuids,
    bool disableCommonAliens)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (subsystem == nullptr || finishedSpawnerGuids == nullptr || matchingBefore == nullptr
        || selectedGuids == nullptr || preservedGuids == nullptr
        || Replay::NativeApi::Functions().GetMassEnemySpawnSubsystem == nullptr)
    {
        LOG_WARN("Replay: reset preflight denied; authoritative subsystem binding unavailable");
        return false;
    }

    *subsystem = Replay::NativeApi::Functions().GetMassEnemySpawnSubsystem(world);
    if (*subsystem == nullptr || !ReadFinishedSpawnerGuids(*subsystem, finishedSpawnerGuids)
        || !CaptureFinishedGuidBatch(*finishedSpawnerGuids, matchingBefore,
            selectedGuids, preservedGuids, disableCommonAliens))
    {
        LOG_WARN("Replay: reset preflight denied; authoritative live finished set layout or snapshot unavailable");
        return false;
    }

    LOG_INFO("Replay: ordinary catalog entries considered=%llu; selected live finished records before=%llu",
        static_cast<unsigned long long>(_selection.AuthoredOrdinaryCount),
        static_cast<unsigned long long>(*matchingBefore));
#ifdef _DEBUG
    LOG_INFO("Replay: ordinary reset targets selected=%llu; Debug DisableCommonAliens=%s; zero-selected-expected=%s; foundable-regeneration=continues infection-regeneration=staged",
        static_cast<unsigned long long>(selectedGuids->size()),
        disableCommonAliens ? "on" : "off",
        disableCommonAliens ? "yes" : "no");
#else
    LOG_INFO("Replay: ordinary reset targets selected=%llu; Debug suppression=compiled-out; zero-selected-expected=no; foundable-regeneration=continues infection-regeneration=enabled",
        static_cast<unsigned long long>(selectedGuids->size()));
#endif
    return true;
#else
    (void)world;
    (void)subsystem;
    (void)finishedSpawnerGuids;
    (void)matchingBefore;
    (void)selectedGuids;
    (void)preservedGuids;
    (void)disableCommonAliens;
    return false;
#endif
}

/** Admits only a resident-free ordinary batch with no native spawner work. */
bool SpawnerRegeneration::PreflightOrdinarySpawnerBatch(SDK::UWorld* world,
    std::size_t matchingFinishedRecords,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (!CanInspectOrdinarySpawnerBatch(world, matchingFinishedRecords, selectedGuids)
        || !ConfirmNoResidentCatalogActors(world, selectedGuids)
        || !ConfirmNoNativeSpawnerWork(world, selectedGuids))
    {
        return false;
    }

    LOG_INFO("Replay: clean unloaded ordinary-spawner reset preflight passed; selected finished records=%llu",
        static_cast<unsigned long long>(matchingFinishedRecords));
    return true;
#else
    (void)world;
    (void)matchingFinishedRecords;
    (void)selectedGuids;
    return false;
#endif
}

/** Removes one coordinated target batch and verifies all selected and preserved records. */
bool SpawnerRegeneration::ApplyFinishedSpawnerReset(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
    bool globalActiveBefore, int32_t radiationBefore)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || world != FacilityInspection::CurrentWorld(_self) || subsystem == nullptr
        || Replay::NativeApi::Functions().UnregisterExecutedSpawnerGuid == nullptr)
    {
        LOG_WARN("Replay: reset preflight denied; native unregister binding or world changed");
        return false;
    }

    LOG_INFO("Replay: invoking native per-GUID unregister batch on the authoritative world; targets=%llu",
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
#else
    (void)world;
    (void)subsystem;
    (void)finishedSpawnerGuids;
    (void)selectedGuids;
    (void)preservedGuids;
    (void)globalActiveBefore;
    (void)radiationBefore;
    return false;
#endif
}

/** Resolves the selected world's live finished set through the verified +0x90 member row. */
bool SpawnerRegeneration::ReadFinishedSpawnerGuids(SDK::UMassEnemySpawnSubsystem* subsystem,
    void** finishedSpawnerGuids)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (subsystem == nullptr || finishedSpawnerGuids == nullptr
        || Replay::NativeApi::Functions().LiveFinishedSpawnerGuids.Offset < 0
        || Replay::NativeApi::Functions().LiveFinishedSpawnerGuids.Size != sizeof(SDK::TSet<SDK::FGuid>))
    {
        return false;
    }

    *finishedSpawnerGuids = reinterpret_cast<std::uint8_t*>(subsystem)
        + Replay::NativeApi::Functions().LiveFinishedSpawnerGuids.Offset;
    return true;
#else
    (void)subsystem;
    (void)finishedSpawnerGuids;
    return false;
#endif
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
#ifdef MODLOADER_CLIENT_BUILD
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
#else
    (void)world;
    (void)selectedGuids;
    (void)validSpawnerEntities;
    (void)invalidSpawnerHandles;
    return false;
#endif
}

/** Inspects selected GUID ownership in the authoritative, non-consuming request set. */
bool SpawnerRegeneration::InspectPendingSpawnRequests(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    std::size_t* pendingSelectedRequests)
{
#ifdef MODLOADER_CLIENT_BUILD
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
#else
    (void)world;
    (void)selectedGuids;
    (void)pendingSelectedRequests;
    return false;
#endif
}

/** Reads the manager pointer from the validated world Mass entity subsystem field. */
bool SpawnerRegeneration::ReadWorldMassEntityManager(SDK::UWorld* world,
    void** entityManager)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || entityManager == nullptr || Replay::NativeApi::Functions().GetMassEntitySubsystem == nullptr
        || Replay::NativeApi::Functions().MassEntityManager.Offset < 0 || Replay::NativeApi::Functions().MassEntityManager.Size != 0x10)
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
#else
    (void)world;
    (void)entityManager;
    return false;
#endif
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
#ifdef MODLOADER_CLIENT_BUILD
    std::size_t residentCatalogActors = 0;
    if (!InspectCatalogActorResidency(world, selectedGuids, &residentCatalogActors))
    {
        LOG_WARN("Replay: reset preflight denied; resident ULevel::Actors relationships were not inspectable");
        return false;
    }

    if (residentCatalogActors != 0)
    {
        LOG_WARN("Replay: reset preflight denied; selected catalog actors remain resident=%llu",
            static_cast<unsigned long long>(residentCatalogActors));
        return false;
    }

    LOG_INFO("Replay: current catalog-cell residency check passed; selected resident actors=0");
    return true;
#else
    (void)world;
    (void)selectedGuids;
    return false;
#endif
}

/** Requires no selected handler registration or queued spawn request in the live world. */
bool SpawnerRegeneration::ConfirmNoNativeSpawnerWork(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids)
{
#ifdef MODLOADER_CLIENT_BUILD
    std::size_t validSpawnerEntities = 0;
    std::size_t invalidSpawnerHandles = 0;
    if (!InspectRegisteredSpawnerEntities(world, selectedGuids,
        &validSpawnerEntities, &invalidSpawnerHandles))
    {
        LOG_WARN("Replay: reset preflight denied; authoritative Mass handler map or entity-manager inspection failed");
        return false;
    }

    if (validSpawnerEntities != 0 || invalidSpawnerHandles != 0)
    {
        LOG_WARN("Replay: reset preflight denied; selected GUIDs retain Mass spawner registrations valid=%llu invalid=%llu",
            static_cast<unsigned long long>(validSpawnerEntities),
            static_cast<unsigned long long>(invalidSpawnerHandles));
        return false;
    }

    LOG_INFO("Replay: selected Mass spawner map entries=0; matching handles verified through the authoritative entity manager");
    std::size_t pendingSelectedRequests = 0;
    if (!InspectPendingSpawnRequests(world, selectedGuids, &pendingSelectedRequests))
    {
        LOG_WARN("Replay: reset preflight denied; authoritative spawn request set could not be inspected");
        return false;
    }

    if (pendingSelectedRequests != 0)
    {
        LOG_WARN("Replay: reset preflight denied; selected GUIDs retain pending spawn requests=%llu",
            static_cast<unsigned long long>(pendingSelectedRequests));
        return false;
    }

    LOG_INFO("Replay: selected pending spawn requests=0; native completed-Burst ownership invariant accepted");
    return true;
#else
    (void)world;
    (void)selectedGuids;
    return false;
#endif
}

/** Validates the current authoritative game-thread and finished-set snapshot gates. */
bool SpawnerRegeneration::CanInspectOrdinarySpawnerBatch(SDK::UWorld* world,
    std::size_t matchingFinishedRecords,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || world != FacilityInspection::CurrentWorld(_self)
        || _self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
        || _self->hooks->Engine->IsGameThread == nullptr || !_self->hooks->Engine->IsGameThread())
    {
        LOG_WARN("Replay: reset preflight denied; current authoritative game-thread world check failed");
        return false;
    }

    if (selectedGuids.size() != matchingFinishedRecords)
    {
        LOG_WARN("Replay: reset preflight denied; live finished-record target snapshot is empty or inconsistent");
        return false;
    }

    return true;
#else
    (void)world;
    (void)matchingFinishedRecords;
    (void)selectedGuids;
    return false;
#endif
}

/** Resolves the selected world's opaque request set through matched native layout. */
bool SpawnerRegeneration::ReadLiveSpawnRequestSet(SDK::UWorld* world, void** requestSet)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || requestSet == nullptr
        || Replay::NativeApi::Functions().GetCrAISpawnRequestSubsystem == nullptr || Replay::NativeApi::Functions().SpawnRequests.Offset < 0
        || Replay::NativeApi::Functions().SpawnRequests.Size != sizeof(CrAISpawnRequestSet))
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
#else
    (void)world;
    (void)requestSet;
    return false;
#endif
}

/** Counts selected spawner GUIDs without consuming or changing queued requests. */
std::size_t SpawnerRegeneration::CountPendingSelectedRequests(const void* requestSet,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (requestSet == nullptr)
    {
        return 0;
    }

    const auto* requests = static_cast<const CrAISpawnRequestSet*>(requestSet);
    std::size_t count = 0;
    for (const auto& request : *requests)
    {
        const SDK::FGuid& spawnerGuid = request.Value().SpawnerGuid;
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
#else
    (void)requestSet;
    (void)selectedGuids;
    return 0;
#endif
}

/** Resolves the handler map instance directly from the supplied authoritative world. */
bool SpawnerRegeneration::ReadLiveSpawnerMap(SDK::UWorld* world, void** spawners)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || spawners == nullptr
        || Replay::NativeApi::Functions().GetMassEnemyAiHandlerSubsystem == nullptr || Replay::NativeApi::Functions().HandlerSpawners.Offset < 0
        || Replay::NativeApi::Functions().HandlerSpawners.Size != sizeof(SDK::TMap<SDK::FGuid, SDK::FMassEntityHandle>))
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
#else
    (void)world;
    (void)spawners;
    return false;
#endif
}

/** Counts selected handler entries and validates each mapped Mass handle. */
void SpawnerRegeneration::CountSelectedSpawnerEntityStates(const void* spawners,
    void* entityManager, const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    std::size_t* validSpawnerEntities, std::size_t* invalidSpawnerHandles)
{
#ifdef MODLOADER_CLIENT_BUILD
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
#else
    (void)spawners;
    (void)entityManager;
    (void)selectedGuids;
    (void)validSpawnerEntities;
    (void)invalidSpawnerHandles;
#endif
}

/** Inspects SDK-validated ULevel::Actors only in the authoritative world's loaded levels. */
bool SpawnerRegeneration::InspectCatalogActorResidency(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    std::size_t* residentCatalogActors)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || residentCatalogActors == nullptr || world->Levels.Num() == 0)
    {
        return false;
    }

    *residentCatalogActors = 0;
    for (SDK::ULevel* level : world->Levels)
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

        if (!InspectOneResidentLevelActors(&level->Actors, selectedGuids,
            residentCatalogActors))
        {
            return false;
        }
    }

    return true;
#else
    (void)world;
    (void)selectedGuids;
    (void)residentCatalogActors;
    return false;
#endif
}

/** Counts selected native SpawnerGuid values in one level's validated actor array. */
bool SpawnerRegeneration::InspectOneResidentLevelActors(const UC::TArray<SDK::AActor*>* actors,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    std::size_t* residentCatalogActors)
{
#ifdef MODLOADER_CLIENT_BUILD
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
#else
    (void)actors;
    (void)selectedGuids;
    (void)residentCatalogActors;
    return false;
#endif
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
#ifdef MODLOADER_CLIENT_BUILD
    const std::size_t matchingRemaining = CountGuidSnapshot(finishedSpawnerGuids, selectedGuids);
    const auto* liveSet = static_cast<const SDK::TSet<SDK::FGuid>*>(finishedSpawnerGuids);
    const bool preservedUnchanged = CountGuidSnapshot(finishedSpawnerGuids, preservedGuids)
        == preservedGuids.size() && liveSet->Num() == preservedGuids.size();
    bool globalActiveAfter = false;
    const bool completionKnown = _selection.ReadCompletion(
        static_cast<SDK::ACrGameStateBase*>(world->GameState), &globalActiveAfter);
    const int32_t radiationAfter = world->GameState != nullptr
        && static_cast<SDK::ACrGameStateBase*>(world->GameState)->MapMenuDataReplicationHelper != nullptr
        ? static_cast<SDK::ACrGameStateBase*>(world->GameState)->MapMenuDataReplicationHelper->CurrentRadiationLevelReplicated
        : -1;
    LOG_INFO("Replay: native reset invocation complete; selected=%llu removed=%llu remaining=%llu preserved-finished-records=%llu unchanged=%s FE-active-before/after=%s/%s radiation-before/after=%d/%d",
        static_cast<unsigned long long>(selectedGuids.size()), static_cast<unsigned long long>(removed),
        static_cast<unsigned long long>(matchingRemaining),
        static_cast<unsigned long long>(preservedGuids.size()), preservedUnchanged ? "yes" : "no",
        globalActiveBefore ? "Active" : "not-Active",
        completionKnown && globalActiveAfter ? "Active" : "changed/unknown",
        radiationBefore, radiationAfter);
    return removed == selectedGuids.size() && matchingRemaining == 0 && preservedUnchanged
        && completionKnown && globalActiveBefore && globalActiveAfter
        && radiationBefore >= 0 && radiationBefore == radiationAfter;
#else
    (void)world;
    (void)finishedSpawnerGuids;
    (void)selectedGuids;
    (void)preservedGuids;
    (void)removed;
    (void)globalActiveBefore;
    (void)radiationBefore;
    return false;
#endif
}
}
