/**
 * Implements read-only FE1 actor diagnostics and Debug ordinary Mass spawner observation.
 *
 * Catalog spawners are captured through existing actor callbacks and joined to native Mass owners.
 * The implementation does not enumerate the global UObject array or Mass entity manager.
 */
#include "FE1Diagnostics.h"

#include "Native/NativeApi.h"
#include "Services/Facility/FacilityInspection.h"
#include "FE1SpawnerCatalog.h"
#include "FE1Progression.h"

#pragma push_macro("min")
#pragma push_macro("max")
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <cstdarg>
#ifdef _DEBUG
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>
#endif
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>

#include "plugin_helpers.h"

#include "Chimera_classes.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#ifdef _DEBUG
#include "MassAIPrototypeEnemyRuntime_classes.hpp"
#include "Chimera_structs.hpp"
#include "MassEntity_structs.hpp"
#endif
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace
{
    constexpr char AccessPanelClassName[] = "BP_ForgottenEngine_EntryTerminal_C";

    struct AccessPanelClassMatch
    {
        SDK::FWeakObjectPtr Identity{};
        bool Matches = false;
    };

    std::unordered_map<const SDK::UStruct*, AccessPanelClassMatch> g_accessPanelClassMatches;

#ifdef _DEBUG
    /** Stores copied request counts so the native request map is read only once per sample. */
    struct SpawnerRequestCount
    {
        SDK::FGuid Guid{};
        std::size_t Count = 0;
    };

    struct SpawnerTriggerComponentObservation
    {
        SDK::FWeakObjectPtr Identity{};
        SDK::UActorComponent* Address = nullptr;
        std::string Name;
        bool HasWeakIdentity = false;
        bool IsSphere = false;
    };

    using CrAISpawnRequestMap = SDK::TMap<SDK::FCrAISpawnRequestHandle, SDK::FCrAISpawnRequestData>;
    using SpawnerHandleMap = SDK::TMap<SDK::FGuid, SDK::FMassEntityHandle>;
    using SpawnerGuidSet = SDK::TSet<SDK::FGuid>;

    struct OrdinarySpawnerObservation
    {
        SDK::FWeakObjectPtr ActorIdentity{};
        SDK::FWeakObjectPtr WorldIdentity{};
        std::vector<SpawnerTriggerComponentObservation> TriggerComponents;
        double SecondsSinceLastReport = 0.0;
        double TriggerComponentRetrySeconds = 5.0;
        bool TriggerComponentsCaptured = false;
        std::string LastSnapshot;
        bool HasSnapshot = false;
    };

    constexpr std::size_t MaximumSpawnerSnapshotsPerObservation = 4;
    constexpr double SpawnerTriggerDiscoveryRetryIntervalSeconds = 5.0;

    enum class SpawnerTriggerClassResolution
    {
        NotAttempted,
        Available,
        Failed
    };

    IPluginSelf* g_spawnerObservationSelf = nullptr;
    std::unordered_map<std::uint64_t, OrdinarySpawnerObservation> g_ordinarySpawnerObservations;
    std::vector<SpawnerRequestCount> g_spawnerRequestCounts;
    SDK::UClass* g_spawnerTriggerBoxClass = nullptr;
    SDK::UClass* g_spawnerTriggerSphereClass = nullptr;
    std::uint64_t g_lastObservedSpawnerKey = 0;
    double g_spawnerRequestRefreshSeconds = 5.0;
    bool g_spawnerRequestCountsAvailable = false;
    SpawnerTriggerClassResolution g_spawnerTriggerClassResolution =
        SpawnerTriggerClassResolution::NotAttempted;
    const char* g_spawnerTriggerDiscoveryFailureReason = nullptr;
    const char* g_lastReportedSpawnerTriggerDiscoveryFailureReason = nullptr;
    bool g_spawnerRequestRefreshAttempted = false;

    template <typename TTrigger>
    void AppendTriggerSnapshot(std::string& snapshot, const char* shape,
        const std::string& componentName, const char* identityValidation, const TTrigger* trigger)
    {
        snapshot.append(shape);
        snapshot.push_back('[');
        snapshot.append(componentName);
        snapshot.append("]{");
        snapshot.append("identityValidation = ");
        snapshot.append(identityValidation);
        snapshot.append(", ");
        if (trigger == nullptr)
        {
            snapshot.append("triggerType = unavailable, aggroOnEnter = unavailable, playerOverlaps = unavailable, enterEvents = unavailable, exitEvents = unavailable}");
            return;
        }
        snapshot.append("triggerType = ");
        snapshot.append(std::to_string(static_cast<std::int32_t>(trigger->TriggerType)));
        snapshot.append(", aggroOnEnter = ");
        snapshot.append(trigger->bActivateAiAggroOnEnter ? "true" : "false");
        snapshot.append(", playerOverlaps = ");
        const auto& playerIds = trigger->PlayerIdsInside;
        if (playerIds.Num() < 0 || playerIds.Max() < playerIds.Num()
            || (playerIds.Max() > 0 && playerIds.GetDataPtr() == nullptr))
        {
            g_spawnerTriggerDiscoveryFailureReason = "authored trigger overlap array is malformed";
            snapshot.append("unavailable");
        }
        else
        {
            snapshot.push_back('[');
            for (std::int32_t index = 0; index < playerIds.Num(); ++index)
            {
                if (index != 0)
                {
                    snapshot.push_back(',');
                }
                snapshot.append(std::to_string(playerIds[index]));
            }
            snapshot.push_back(']');
        }
        snapshot.append(", enterEvents = ");
        snapshot.append(std::to_string(trigger->TriggerLogic.EnterCount));
        snapshot.append(", exitEvents = ");
        snapshot.append(std::to_string(trigger->TriggerLogic.ExitCount));
        snapshot.push_back('}');
    }

    bool ResolveSpawnerTriggerClassIdentities()
    {
        if (g_spawnerTriggerClassResolution == SpawnerTriggerClassResolution::Failed)
        {
            return false;
        }

        if (g_spawnerTriggerClassResolution == SpawnerTriggerClassResolution::Available)
        {
            if (g_spawnerTriggerBoxClass != nullptr && g_spawnerTriggerSphereClass != nullptr)
            {
                g_spawnerTriggerDiscoveryFailureReason = nullptr;
                return true;
            }

            g_spawnerTriggerBoxClass = nullptr;
            g_spawnerTriggerSphereClass = nullptr;
            g_spawnerTriggerClassResolution = SpawnerTriggerClassResolution::Failed;
            g_spawnerTriggerDiscoveryFailureReason = "cached native trigger class pointer unavailable";
            return false;
        }

        // Generated StaticClass getters retry global object lookup while their cached pointer is null.
        // Latch the attempt first so one failed lookup cannot rescan GObjects on later ticks.
        g_spawnerTriggerClassResolution = SpawnerTriggerClassResolution::Failed;
        auto* boxClass = SDK::UMassEnemySpawnerTriggerBox::StaticClass();
        if (boxClass == nullptr)
        {
            g_spawnerTriggerDiscoveryFailureReason = "SDK StaticClass lookup failed for MassEnemySpawnerTriggerBox";
            return false;
        }
        auto* sphereClass = SDK::UMassEnemySpawnerTriggerSphere::StaticClass();
        if (sphereClass == nullptr)
        {
            g_spawnerTriggerDiscoveryFailureReason = "SDK StaticClass lookup failed for MassEnemySpawnerTriggerSphere";
            return false;
        }

        g_spawnerTriggerBoxClass = boxClass;
        g_spawnerTriggerSphereClass = sphereClass;
        g_spawnerTriggerClassResolution = SpawnerTriggerClassResolution::Available;
        g_spawnerTriggerDiscoveryFailureReason = nullptr;
        return true;
    }

    std::string ReadActorTriggerSnapshot(SDK::AAbstractMassEnemySpawner* actor,
        OrdinarySpawnerObservation& observation)
    {
        if (actor == nullptr)
        {
            g_spawnerTriggerDiscoveryFailureReason = "spawner actor unavailable during trigger discovery";
            return "triggerComponents = unavailable";
        }

        if (g_spawnerTriggerClassResolution != SpawnerTriggerClassResolution::Available
            || g_spawnerTriggerBoxClass == nullptr || g_spawnerTriggerSphereClass == nullptr)
        {
            return "triggerComponents = unavailable";
        }

        std::vector<SDK::UActorComponent*> boxComponents;
        std::vector<SDK::UActorComponent*> sphereComponents;
        bool boxComponentsQueried = false;
        bool sphereComponentsQueried = false;
        const auto queryComponents = [&](bool isSphere)
        {
            bool& queried = isSphere ? sphereComponentsQueried : boxComponentsQueried;
            if (queried)
            {
                return true;
            }
            queried = true;

            SDK::UClass* componentClass = isSphere
                ? g_spawnerTriggerSphereClass
                : g_spawnerTriggerBoxClass;
            const auto components = actor->K2_GetComponentsByClass(componentClass);
            if (components.Num() < 0 || components.Max() < components.Num()
                || (components.Max() > 0 && components.GetDataPtr() == nullptr))
            {
                g_spawnerTriggerDiscoveryFailureReason = isSphere
                    ? "actor-local sphere trigger array is malformed"
                    : "actor-local box trigger array is malformed";
                return false;
            }
            auto& destination = isSphere ? sphereComponents : boxComponents;
            destination.reserve(static_cast<std::size_t>(components.Num()));
            for (std::int32_t index = 0; index < components.Num(); ++index)
            {
                if (components[index] == nullptr)
                {
                    g_spawnerTriggerDiscoveryFailureReason = isSphere
                        ? "actor-local sphere trigger array contains a null component"
                        : "actor-local box trigger array contains a null component";
                    return false;
                }
                destination.push_back(components[index]);
            }
            return true;
        };

        const bool capturedThisSample = !observation.TriggerComponentsCaptured;
        if (capturedThisSample)
        {
            if (observation.TriggerComponentRetrySeconds < SpawnerTriggerDiscoveryRetryIntervalSeconds)
            {
                return "triggerComponents = unavailable";
            }
            observation.TriggerComponentRetrySeconds = 0.0;
            if (!queryComponents(false) || !queryComponents(true))
            {
                return "triggerComponents = unavailable";
            }

            std::vector<SpawnerTriggerComponentObservation> stagedComponents;
            const auto stageComponents = [&](const std::vector<SDK::UActorComponent*>& liveComponents,
                bool isSphere)
            {
                for (SDK::UActorComponent* component : liveComponents)
                {
                    SDK::FWeakObjectPtr identity{};
                    const bool hasWeakIdentity = Replay::FacilityInspection::TryCaptureWeakIdentity(
                        component, &identity);
                    stagedComponents.push_back({identity, component, component->GetName(),
                        hasWeakIdentity, isSphere});
                }
            };
            stageComponents(boxComponents, false);
            stageComponents(sphereComponents, true);
            observation.TriggerComponents = std::move(stagedComponents);
            observation.TriggerComponentsCaptured = true;
            g_spawnerTriggerDiscoveryFailureReason = nullptr;
        }
        else
        {
            bool needsBoxMembershipCheck = false;
            bool needsSphereMembershipCheck = false;
            for (const SpawnerTriggerComponentObservation& component : observation.TriggerComponents)
            {
                needsBoxMembershipCheck = needsBoxMembershipCheck
                    || (!component.HasWeakIdentity && !component.IsSphere);
                needsSphereMembershipCheck = needsSphereMembershipCheck
                    || (!component.HasWeakIdentity && component.IsSphere);
            }
            if ((needsBoxMembershipCheck && !queryComponents(false))
                || (needsSphereMembershipCheck && !queryComponents(true)))
            {
                observation.TriggerComponents.clear();
                observation.TriggerComponentsCaptured = false;
                observation.TriggerComponentRetrySeconds = 0.0;
                return "triggerComponents = unavailable";
            }
        }

        std::string result;
        for (const SpawnerTriggerComponentObservation& component : observation.TriggerComponents)
        {
            SDK::UActorComponent* trigger = nullptr;
            const char* identityValidation = "weakIdentity";
            if (component.HasWeakIdentity)
            {
                if (Replay::NativeApi::Functions().FoundableWeakValid(&component.Identity))
                {
                    trigger = static_cast<SDK::UActorComponent*>(component.Identity.Get());
                }
                if (trigger != component.Address)
                {
                    g_spawnerTriggerDiscoveryFailureReason = "cached trigger component weak identity expired";
                    observation.TriggerComponents.clear();
                    observation.TriggerComponentsCaptured = false;
                    observation.TriggerComponentRetrySeconds = 0.0;
                    return "triggerComponents = unavailable";
                }
            }
            else
            {
                const auto& liveComponents = component.IsSphere ? sphereComponents : boxComponents;
                const auto liveComponent = std::find(liveComponents.begin(), liveComponents.end(),
                    component.Address);
                if (liveComponent == liveComponents.end()
                    || (*liveComponent)->GetName() != component.Name)
                {
                    g_spawnerTriggerDiscoveryFailureReason = "cached trigger component is missing or replaced in its actor";
                    observation.TriggerComponents.clear();
                    observation.TriggerComponentsCaptured = false;
                    observation.TriggerComponentRetrySeconds = 0.0;
                    return "triggerComponents = unavailable";
                }
                trigger = *liveComponent;
                identityValidation = "actorMembership";
            }

            if (component.IsSphere)
            {
                AppendTriggerSnapshot(result, "sphere", component.Name, identityValidation,
                    static_cast<const SDK::UMassEnemySpawnerTriggerSphere*>(trigger));
            }
            else
            {
                AppendTriggerSnapshot(result, "box", component.Name, identityValidation,
                    static_cast<const SDK::UMassEnemySpawnerTriggerBox*>(trigger));
            }
            result.push_back(' ');
        }
        return result.empty() ? "triggerComponents = none (actor-local discovery)" : result;
    }
#endif
}

namespace Replay
{
FE1Diagnostics::FE1Diagnostics(IPluginSelf* self)
    : _self(self)
{
}

/** Filters one callback object by direct class identity and reports only target actors. */
void FE1Diagnostics::ObserveActor(SDK::AActor* actor)
{
#ifdef _DEBUG
    if (actor != nullptr && FacilityInspection::IsActorClass(actor, "AbstractMassEnemySpawner"))
    {
        auto* spawner = static_cast<SDK::AAbstractMassEnemySpawner*>(actor);
        SDK::FGuid guid{};
        if (FacilityInspection::ReadSpawnerGuid(spawner, &guid)
            && FE1SpawnerCatalog::ContainsGuid(static_cast<std::uint32_t>(guid.A),
                static_cast<std::uint32_t>(guid.B), static_cast<std::uint32_t>(guid.C),
                static_cast<std::uint32_t>(guid.D)))
        {
            SDK::ULevel* level = actor->GetLevel();
            SDK::UWorld* actorWorld = level != nullptr
                ? *NativeApi::Functions().Mapped.LevelOwningWorld.In(level)
                : nullptr;
            if (actorWorld != nullptr)
            {
                SDK::FWeakObjectPtr actorIdentity{};
                SDK::FWeakObjectPtr worldIdentity{};
                if (FacilityInspection::TryCaptureWeakIdentity(actor, &actorIdentity)
                    && FacilityInspection::TryCaptureWeakIdentity(actorWorld, &worldIdentity))
                {
                    const std::uint64_t key = (static_cast<std::uint64_t>(
                        static_cast<std::uint32_t>(actorIdentity.ObjectIndex)) << 32)
                        | static_cast<std::uint32_t>(actorIdentity.ObjectSerialNumber);
                    OrdinarySpawnerObservation observation{};
                    observation.ActorIdentity = actorIdentity;
                    observation.WorldIdentity = worldIdentity;
                    g_ordinarySpawnerObservations.insert_or_assign(key, std::move(observation));
                }
            }
        }
    }
#endif
    const auto cached = g_accessPanelClassMatches.find(actor->Class);
    if (cached != g_accessPanelClassMatches.end())
    {
        if (cached->second.Identity.ObjectIndex == actor->Class->Index
            && NativeApi::Functions().FoundableWeakValid(&cached->second.Identity))
        {
            if (cached->second.Matches)
            {
                ObserveAccessPanel(actor, AccessPanelClassName);
            }
            return;
        }

        g_accessPanelClassMatches.erase(cached);
    }

    bool isAccessPanel = actor->Class->GetName() == AccessPanelClassName;
    SDK::FWeakObjectPtr identity{};
    if (FacilityInspection::TryCaptureWeakIdentity(actor->Class, &identity))
    {
        g_accessPanelClassMatches.emplace(actor->Class,
            AccessPanelClassMatch{identity, isAccessPanel});
    }
    if (isAccessPanel)
    {
        ObserveAccessPanel(actor, AccessPanelClassName);
    }
}

void FE1Diagnostics::ClearClassClassificationCache()
{
    g_accessPanelClassMatches.clear();
#ifdef _DEBUG
    g_ordinarySpawnerObservations.clear();
    g_spawnerRequestCounts.clear();
    g_spawnerRequestCountsAvailable = false;
    g_lastObservedSpawnerKey = 0;
    g_spawnerRequestRefreshSeconds = 5.0;
    g_spawnerRequestRefreshAttempted = false;
#endif
}

#ifdef _DEBUG
/** Installs passive callbacks that always preserve the original spawner operation. */
void FE1Diagnostics::InitializeOrdinarySpawnerObservation(IPluginSelf* self)
{
    g_spawnerObservationSelf = self;
    if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
        || self->hooks->Engine->IsGameThread == nullptr)
    {
        LOG_WARN("Replay: Debug ordinary Mass spawner observation unavailable, game thread contract missing");
        return;
    }

    g_spawnerTriggerBoxClass = nullptr;
    g_spawnerTriggerSphereClass = nullptr;
    g_spawnerTriggerClassResolution = SpawnerTriggerClassResolution::NotAttempted;
    g_spawnerTriggerDiscoveryFailureReason = nullptr;
    g_lastReportedSpawnerTriggerDiscoveryFailureReason = nullptr;
    g_spawnerRequestRefreshSeconds = 5.0;
    g_spawnerRequestRefreshAttempted = false;

    LOG_INFO("Replay: Debug ordinary Mass spawner lifecycle observation initialized");
}

/** Unregisters callback addresses before the Debug plugin can be retired. */
void FE1Diagnostics::ShutdownOrdinarySpawnerObservation(IPluginSelf* self)
{
    static_cast<void>(self);
    g_spawnerObservationSelf = nullptr;
    g_ordinarySpawnerObservations.clear();
    g_spawnerRequestCounts.clear();
    g_spawnerRequestCountsAvailable = false;
    g_spawnerTriggerBoxClass = nullptr;
    g_spawnerTriggerSphereClass = nullptr;
    g_lastObservedSpawnerKey = 0;
    g_spawnerRequestRefreshSeconds = 5.0;
    g_spawnerTriggerClassResolution = SpawnerTriggerClassResolution::NotAttempted;
    g_spawnerTriggerDiscoveryFailureReason = nullptr;
    g_lastReportedSpawnerTriggerDiscoveryFailureReason = nullptr;
    g_spawnerRequestRefreshAttempted = false;
}

/** Reads the native effective custom game settings from the restored game state. */
void FE1Diagnostics::ObserveEffectiveEnemySettings(SDK::UWorld* world, const char* boundary)
{
    SDK::AGameStateBase* baseGameState = world != nullptr
        ? (*NativeApi::Functions().Mapped.WorldGameState.In(world))
        : nullptr;
    if (baseGameState == nullptr || !baseGameState->IsA(SDK::ACrGameStateBase::StaticClass()))
    {
        Logf("ordinary enemy settings unavailable at %s: native game state is null or has an unexpected type",
            boundary != nullptr ? boundary : "unknown boundary");
        return;
    }

    auto* gameState = static_cast<SDK::ACrGameStateBase*>(baseGameState);
    const SDK::FCrCustomGameSettings settings = gameState->GetCustomGameSettings();
    Logf("native enemy settings at %s: disableAllEnemies = %s, passiveEnemies = %s, enemiesAmount = %u, customSettingsApplied = %s",
        boundary != nullptr ? boundary : "unknown boundary",
        settings.bDisableAllEnemies ? "true" : "false",
        settings.bPassiveEnemies ? "true" : "false",
        static_cast<unsigned int>(settings.EnemiesAmount),
        settings.bCustomGameSettingsApplied ? "true" : "false");
}

/** Logs a discovery failure only when its reason differs from the last reported reason. */
void FE1Diagnostics::ReportSpawnerTriggerDiscoveryFailureIfChanged()
{
    const char* failureReason = g_spawnerTriggerDiscoveryFailureReason;
    if (failureReason == nullptr
        || (g_lastReportedSpawnerTriggerDiscoveryFailureReason != nullptr
            && std::strcmp(failureReason, g_lastReportedSpawnerTriggerDiscoveryFailureReason) == 0))
    {
        return;
    }

    g_lastReportedSpawnerTriggerDiscoveryFailureReason = failureReason;
    Logf("Debug spawner trigger discovery unavailable: %s", failureReason);
}

/** Samples only actors captured by the native BeginPlay callback. */
void FE1Diagnostics::ObserveOrdinarySpawners(SDK::UWorld* world, float deltaSeconds)
{
    if (world == nullptr || g_spawnerObservationSelf == nullptr
        || g_spawnerObservationSelf->hooks == nullptr
        || g_spawnerObservationSelf->hooks->Engine == nullptr
        || g_spawnerObservationSelf->hooks->Engine->IsGameThread == nullptr
        || !g_spawnerObservationSelf->hooks->Engine->IsGameThread())
    {
        return;
    }

    if (g_ordinarySpawnerObservations.empty())
    {
        return;
    }

    if (std::isfinite(deltaSeconds) && deltaSeconds > 0.0f)
    {
        g_spawnerRequestRefreshSeconds += deltaSeconds;
        for (auto& entry : g_ordinarySpawnerObservations)
        {
            entry.second.SecondsSinceLastReport += deltaSeconds;
            entry.second.TriggerComponentRetrySeconds = (std::min)(SpawnerTriggerDiscoveryRetryIntervalSeconds,
                entry.second.TriggerComponentRetrySeconds + deltaSeconds);
        }
    }
    ResolveSpawnerTriggerClassIdentities();
    ReportSpawnerTriggerDiscoveryFailureIfChanged();
    if (!g_spawnerRequestRefreshAttempted || g_spawnerRequestRefreshSeconds >= 5.0)
    {
        RefreshPendingSpawnerRequests(world);
        g_spawnerRequestRefreshSeconds = std::fmod(g_spawnerRequestRefreshSeconds, 5.0);
        g_spawnerRequestRefreshAttempted = true;
    }

    std::vector<std::uint64_t> observationKeys;
    observationKeys.reserve(g_ordinarySpawnerObservations.size());
    for (const auto& entry : g_ordinarySpawnerObservations)
    {
        observationKeys.push_back(entry.first);
    }

    std::size_t startIndex = 0;
    for (std::size_t index = 0; index < observationKeys.size(); ++index)
    {
        if (observationKeys[index] == g_lastObservedSpawnerKey)
        {
            startIndex = (index + 1) % observationKeys.size();
            break;
        }
    }
    const std::size_t observationCount = std::min(
        MaximumSpawnerSnapshotsPerObservation, observationKeys.size());
    for (std::size_t index = 0; index < observationCount; ++index)
    {
        const std::uint64_t key = observationKeys[(startIndex + index) % observationKeys.size()];
        g_lastObservedSpawnerKey = key;
        auto observationIterator = g_ordinarySpawnerObservations.find(key);
        if (observationIterator == g_ordinarySpawnerObservations.end())
        {
            continue;
        }

        auto& observation = observationIterator->second;
        if (!NativeApi::Functions().FoundableWeakValid(&observation.ActorIdentity)
            || !NativeApi::Functions().FoundableWeakValid(&observation.WorldIdentity))
        {
            Logf("ordinary spawner observation retired: actor identity is no longer valid");
            g_ordinarySpawnerObservations.erase(observationIterator);
            continue;
        }

        SDK::UObject* actorObject = observation.ActorIdentity.Get();
        SDK::UObject* worldObject = observation.WorldIdentity.Get();
        if (actorObject == nullptr || worldObject != world)
        {
            continue;
        }

        auto* actor = static_cast<SDK::AActor*>(actorObject);
        SDK::ULevel* actorLevel = actor->GetLevel();
        SDK::UWorld* actorWorld = actorLevel != nullptr
            ? *NativeApi::Functions().Mapped.LevelOwningWorld.In(actorLevel)
            : nullptr;
        if (actorLevel == nullptr || actorWorld != world
            || !FacilityInspection::IsLevelResidentInWorld(world, actorLevel))
        {
            Logf("ordinary spawner observation retired: actor left its owning world");
            g_ordinarySpawnerObservations.erase(observationIterator);
            continue;
        }
        ObserveOrdinarySpawner(actor, "round-robin sample", false);
        ReportSpawnerTriggerDiscoveryFailureIfChanged();
    }
}

/** Logs a transition snapshot for one placement while its actor callback is valid. */
void FE1Diagnostics::ObserveOrdinarySpawner(SDK::AActor* actor, const char* boundary, bool force)
{
    if (actor == nullptr || g_spawnerObservationSelf == nullptr
        || !FacilityInspection::IsActorClass(actor, "AbstractMassEnemySpawner"))
    {
        return;
    }

    auto* spawner = static_cast<SDK::AAbstractMassEnemySpawner*>(actor);
    SDK::FGuid guid{};
    if (!FacilityInspection::ReadSpawnerGuid(spawner, &guid)
        || !FE1SpawnerCatalog::ContainsGuid(static_cast<std::uint32_t>(guid.A),
            static_cast<std::uint32_t>(guid.B), static_cast<std::uint32_t>(guid.C),
            static_cast<std::uint32_t>(guid.D)))
    {
        return;
    }

    SDK::FWeakObjectPtr identity{};
    if (!FacilityInspection::TryCaptureWeakIdentity(actor, &identity))
    {
        return;
    }
    const std::uint64_t key = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(identity.ObjectIndex)) << 32)
        | static_cast<std::uint32_t>(identity.ObjectSerialNumber);
    auto observationIterator = g_ordinarySpawnerObservations.find(key);
    if (observationIterator == g_ordinarySpawnerObservations.end())
    {
        return;
    }

    auto& observation = observationIterator->second;
    FE1Diagnostics diagnostics(g_spawnerObservationSelf);
    std::string snapshot;
    const char* properties[]{"bTriggerActive", "SpawnerState", "SpawnedEntitiesCount", "ActiveEntitiesCount"};
    long spawnedCount = 0;
    bool firstProperty = true;
    for (const char* propertyName : properties)
    {
        if (!firstProperty)
        {
            snapshot.append(", ");
        }
        firstProperty = false;
        snapshot.append(propertyName);
        snapshot.append(" = ");
        const std::string propertyValue = diagnostics.ReadPropertyText(actor, propertyName);
        snapshot.append(propertyValue);
        if (propertyName == properties[2])
        {
            spawnedCount = std::strtol(propertyValue.c_str(), nullptr, 10);
        }
    }
    SDK::ULevel* level = actor->GetLevel();
    SDK::UWorld* actorWorld = level != nullptr
        ? *NativeApi::Functions().Mapped.LevelOwningWorld.In(level)
        : nullptr;
    snapshot.append(", ");
    snapshot.append(ReadActorTriggerSnapshot(spawner, observation));
    snapshot.append(", ");
    snapshot.append("resetBatchTarget = ");
    snapshot.append(FE1Progression::WasResetSpawnerGuid(guid) ? "yes" : "no");
    snapshot.append(", ");
    const std::string massState = ReadMassSpawnerState(actorWorld, guid);
    snapshot.append(massState);
    const char* activeAiLabel = "activeAi = ";
    const std::size_t activeAiOffset = massState.find(activeAiLabel);
    const long activeAi = activeAiOffset == std::string::npos
        ? -1 : std::strtol(massState.c_str() + activeAiOffset + std::strlen(activeAiLabel), nullptr, 10);

    const bool changed = !observation.HasSnapshot || snapshot != observation.LastSnapshot;
    const bool unchangedReportDue = observation.SecondsSinceLastReport >= 5.0;
    if (!force && !changed && !unchangedReportDue)
    {
        return;
    }
    observation.LastSnapshot = snapshot;
    observation.HasSnapshot = true;
    observation.SecondsSinceLastReport = 0.0;

    Logf("ordinary FE1 spawner: actor = %s, class = %s, guid = %08X-%08X-%08X-%08X, world = %s, boundary = %s",
        actor->GetFullName().c_str(),
        actor->Class->GetName().c_str(),
        static_cast<unsigned int>(guid.A), static_cast<unsigned int>(guid.B),
        static_cast<unsigned int>(guid.C), static_cast<unsigned int>(guid.D),
        actorWorld != nullptr ? actorWorld->GetName().c_str() : "<null>",
        boundary != nullptr ? boundary : "unknown");
    Logf("ordinary FE1 spawner state: %s", snapshot.c_str());
    if (spawnedCount > 0 || activeAi > 0)
    {
        Logf("ordinary spawner observation resolved: authoritative enemy creation observed");
        g_ordinarySpawnerObservations.erase(observationIterator);
    }
}

/** Reads the current handler registration, validated Mass handle, and matching fragment. */
std::string FE1Diagnostics::ReadMassSpawnerState(SDK::UWorld* world, const SDK::FGuid& guid)
{
    if (world == nullptr)
    {
        return "handlerRegistered = unavailable, handleValid = unavailable, fragmentGuidMatches = unavailable";
    }

    const auto& api = NativeApi::Functions();
    SDK::UMassEnemyAiHandlerSubsystem* handler = api.GetMassEnemyAiHandlerSubsystem(world);
    SDK::UMassEntitySubsystem* entitySubsystem = api.GetMassEntitySubsystem(world);
    if (handler == nullptr || entitySubsystem == nullptr)
    {
        std::string state = "handlerRegistered = unavailable, handleValid = unavailable, fragmentGuidMatches = unavailable";
        state.append(", ");
        state.append(ReadSpawnerPersistentState(world, guid));
        state.append(", ");
        state.append(ReadSpawnerRequestState(guid));
        return state;
    }

    auto* manager = *reinterpret_cast<void**>(reinterpret_cast<std::uint8_t*>(entitySubsystem)
        + api.MassEntityManager.Offset);
    const auto* handlers = reinterpret_cast<const SpawnerHandleMap*>(
        reinterpret_cast<const std::uint8_t*>(handler) + api.HandlerSpawners.Offset);
    if (manager == nullptr || !handlers->IsValid() || handlers->Num() < 0
        || handlers->Max() < handlers->Num() || handlers->NumAllocated() < handlers->Num())
    {
        std::string state = "handlerMap = unavailable, handleValid = unavailable, fragmentGuidMatches = unavailable";
        state.append(", ");
        state.append(ReadSpawnerPersistentState(world, guid));
        state.append(", ");
        state.append(ReadSpawnerRequestState(guid));
        return state;
    }

    for (const auto& entry : *handlers)
    {
        if (!SameGuid(entry.Key(), guid))
        {
            continue;
        }
        std::string state = FormatSpawnerRegistrationState(handler, manager, entry.Key(), entry.Value());
        state.append(", ");
        state.append(ReadSpawnerPersistentState(world, guid));
        state.append(", ");
        state.append(ReadSpawnerRequestState(guid));
        return state;
    }

    std::string state = "handlerRegistered = false, handleValid = false, fragmentGuidMatches = unavailable";
    state.append(", ");
    state.append(ReadSpawnerPersistentState(world, guid));
    state.append(", ");
    state.append(ReadSpawnerRequestState(guid));
    return state;
}

/** Formats one handler entry after checking its handle against the world Mass manager. */
std::string FE1Diagnostics::FormatSpawnerRegistrationState(SDK::UMassEnemyAiHandlerSubsystem* handler,
    void* manager, const SDK::FGuid& guid, const SDK::FMassEntityHandle& handle)
{
    const auto& api = NativeApi::Functions();
    const bool valid = api.IsMassEntityValid(manager, handle);
    const auto* fragmentType = api.EnemySpawnerFragmentType();
    const auto* fragment = valid && fragmentType != nullptr
        ? static_cast<const std::uint8_t*>(api.FoundableFragment(manager, handle, fragmentType))
        : nullptr;
    const bool identityMatches = fragment != nullptr && std::memcmp(fragment, &guid, sizeof(guid)) == 0;
    bool savedFinished = false;
    bool activated = false;
    bool triggersDisabled = false;
    const char* savedFinishedText = "unavailable";
    if (identityMatches && api.SpawnerFinishedFlag.Offset >= 0
        && api.SpawnerFinishedFlag.Size == sizeof(savedFinished)
        && static_cast<std::uint32_t>(api.SpawnerFinishedFlag.Offset) <= api.SpawnerFragmentSize
        && api.SpawnerFinishedFlag.Size <= api.SpawnerFragmentSize
            - static_cast<std::uint32_t>(api.SpawnerFinishedFlag.Offset))
    {
        std::memcpy(&savedFinished, fragment + api.SpawnerFinishedFlag.Offset, sizeof(savedFinished));
        savedFinishedText = savedFinished ? "true" : "false";
    }

    const auto readMappedBool = [fragment, &api, identityMatches](const ResolvedNativeField& field,
        bool* value) -> bool
    {
        if (!identityMatches || value == nullptr || field.Offset < 0 || field.Size != sizeof(bool)
            || static_cast<std::uint32_t>(field.Offset) > api.SpawnerFragmentSize
            || field.Size > api.SpawnerFragmentSize - static_cast<std::uint32_t>(field.Offset))
        {
            return false;
        }
        std::memcpy(value, fragment + field.Offset, sizeof(bool));
        return true;
    };
    const bool activatedAvailable = readMappedBool(api.SpawnerActivated, &activated);
    const bool triggersDisabledAvailable = readMappedBool(api.SpawnerTriggersDisabled, &triggersDisabled);
    SDK::FMassEnemySpawnerPreset preset{};
    bool presetAvailable = false;
    if (identityMatches && api.SpawnerSpawnData.Offset >= 0
        && api.SpawnerSpawnData.Size == sizeof(preset)
        && static_cast<std::uint32_t>(api.SpawnerSpawnData.Offset) <= api.SpawnerFragmentSize
        && api.SpawnerSpawnData.Size <= api.SpawnerFragmentSize
            - static_cast<std::uint32_t>(api.SpawnerSpawnData.Offset))
    {
        std::memcpy(&preset, fragment + api.SpawnerSpawnData.Offset, sizeof(preset));
        presetAvailable = preset.AiTypePositionCountMappings.IsValid()
            && preset.AiTypePositionCountMappings.Num() >= 0
            && preset.AiTypePositionCountMappings.Num() <= preset.AiTypePositionCountMappings.Max();
    }
    const std::int32_t activeAi = identityMatches
        ? api.GetSpawnerActiveAiCount(handler, guid) : -1;
    char state[1024]{};
    std::snprintf(state, sizeof(state),
        "handlerRegistered = true, handle = %d:%d, handleValid = %s, fragmentGuidMatches = %s, savedFinished = %s, activated = %s, triggersDisabled = %s, activeAi = %d, presetInitialized = %s, presetMappings = %d, currentBurst = %d, desiredBurstCount = %d, spawnStartTimestamp = %.3f, spawnedRecords = unavailable, reservedRecords = unavailable, spawnPermission = unobserved",
        handle.Index, handle.SerialNumber, valid ? "true" : "false",
        identityMatches ? "true" : "false", savedFinishedText,
        activatedAvailable ? (activated ? "true" : "false") : "unavailable",
        triggersDisabledAvailable ? (triggersDisabled ? "true" : "false") : "unavailable",
        activeAi, presetAvailable ? "true" : "unavailable",
        presetAvailable ? preset.AiTypePositionCountMappings.Num() : -1,
        presetAvailable ? preset.CurrentBurst : -1,
        presetAvailable ? preset.DesiredSpawnCountInBurst : -1,
        presetAvailable ? preset.SpawnStartTimestamp : -1.0f);
    std::string result = state;
    return result;
}

/** Reports the live finished set and the save subsystem's executed-spawner set. */
std::string FE1Diagnostics::ReadSpawnerPersistentState(SDK::UWorld* world, const SDK::FGuid& guid)
{
    if (world == nullptr)
    {
        return "finishedGuid = unavailable, executedGuid = unavailable";
    }

    const auto& api = NativeApi::Functions();
    auto* spawnSubsystem = api.GetMassEnemySpawnSubsystem(world);
    auto* saveSubsystem = api.GetMassSaveSubsystem(world);
    if (spawnSubsystem == nullptr || saveSubsystem == nullptr
        || api.LiveFinishedSpawnerGuids.Offset < 0 || api.ExecutedSpawnerGuids.Offset < 0)
    {
        return "finishedGuid = unavailable, executedGuid = unavailable";
    }

    const auto* finished = reinterpret_cast<const SpawnerGuidSet*>(
        reinterpret_cast<const std::uint8_t*>(spawnSubsystem) + api.LiveFinishedSpawnerGuids.Offset);
    const auto* executed = reinterpret_cast<const SpawnerGuidSet*>(
        reinterpret_cast<const std::uint8_t*>(saveSubsystem) + api.ExecutedSpawnerGuids.Offset);
    bool finishedContains = false;
    bool executedContains = false;
    const bool finishedValid = finished != nullptr && finished->IsValid()
        && finished->Num() >= 0 && finished->Max() >= finished->Num()
        && finished->NumAllocated() >= finished->Num();
    const bool executedValid = executed != nullptr && executed->IsValid()
        && executed->Num() >= 0 && executed->Max() >= executed->Num()
        && executed->NumAllocated() >= executed->Num();
    if (finishedValid)
    {
        for (const auto& value : *finished)
        {
            finishedContains = finishedContains || SameGuid(value, guid);
        }
    }
    if (executedValid)
    {
        for (const auto& value : *executed)
        {
            executedContains = executedContains || SameGuid(value, guid);
        }
    }

    char state[128]{};
    std::snprintf(state, sizeof(state), "finishedGuid = %s, executedGuid = %s",
        finishedValid ? (finishedContains ? "present" : "absent") : "unavailable",
        executedValid ? (executedContains ? "present" : "absent") : "unavailable");
    return state;
}

/** Counts requests in the native queue by the existing mapped owning spawner GUID. */
std::string FE1Diagnostics::ReadSpawnerRequestState(const SDK::FGuid& guid)
{
    if (!g_spawnerRequestCountsAvailable)
    {
        return "pendingRequests = unavailable";
    }

    for (const SpawnerRequestCount& requestCount : g_spawnerRequestCounts)
    {
        if (SameGuid(requestCount.Guid, guid))
        {
            char state[64]{};
            std::snprintf(state, sizeof(state), "pendingRequests = %llu",
                static_cast<unsigned long long>(requestCount.Count));
            return state;
        }
    }

    return "pendingRequests = 0";
}

/** Copies request ownership into a short lived value snapshot once per observation pass. */
void FE1Diagnostics::RefreshPendingSpawnerRequests(SDK::UWorld* world)
{
    g_spawnerRequestCounts.clear();
    g_spawnerRequestCountsAvailable = false;
    const auto& api = NativeApi::Functions();
    if (world == nullptr || api.GetCrAISpawnRequestSubsystem == nullptr || api.SpawnRequests.Offset < 0)
    {
        return;
    }

    auto* subsystem = api.GetCrAISpawnRequestSubsystem(world);
    if (subsystem == nullptr)
    {
        return;
    }
    const auto* requests = reinterpret_cast<const CrAISpawnRequestMap*>(
        reinterpret_cast<const std::uint8_t*>(subsystem) + api.SpawnRequests.Offset);
    if (!requests->IsValid() || requests->Num() < 0 || requests->Max() < requests->Num()
        || requests->NumAllocated() < requests->Num())
    {
        return;
    }

    for (const auto& request : *requests)
    {
        const auto* requestGuid = static_cast<const decltype(SDK::FCrAISpawnRequestData::SpawnerGuid)*>(
            api.Mapped.SpawnRequestGuid.In(&request.Value()));
        if (requestGuid == nullptr)
        {
            g_spawnerRequestCounts.clear();
            return;
        }
        auto found = g_spawnerRequestCounts.begin();
        for (; found != g_spawnerRequestCounts.end(); ++found)
        {
            if (SameGuid(found->Guid, *requestGuid))
            {
                ++found->Count;
                break;
            }
        }
        if (found == g_spawnerRequestCounts.end())
        {
            g_spawnerRequestCounts.push_back(SpawnerRequestCount{*requestGuid, 1});
        }
    }
    g_spawnerRequestCountsAvailable = true;
}

/** Compares all native GUID words without requiring SDK comparison operators. */
bool FE1Diagnostics::SameGuid(const SDK::FGuid& first, const SDK::FGuid& second)
{
    return first.A == second.A && first.B == second.B
        && first.C == second.C && first.D == second.D;
}

/** Copies reflected scalar values without retaining borrowed field storage. */
std::string FE1Diagnostics::ReadPropertyText(void* object, const char* propertyName) const
{
    PluginPropertyHandle property = FindProperty(object, propertyName);
    if (property == nullptr || _self == nullptr || _self->hooks == nullptr
        || _self->hooks->ObjectProperties == nullptr)
    {
        return "unavailable";
    }

    auto* properties = _self->hooks->ObjectProperties;
    const PluginPropertyKind kind = properties->GetPropertyKind(property);
    bool boolValue = false;
    int64_t integerValue = 0;
    double floatingPoint = 0.0;
    char value[192]{};
    if (kind == PluginPropertyKind::Bool && properties->GetBoolProperty(object, property, &boolValue))
    {
        std::snprintf(value, sizeof(value), "%s", boolValue ? "true" : "false");
        return value;
    }
    if (kind == PluginPropertyKind::Int && properties->GetIntProperty(object, property, &integerValue))
    {
        std::snprintf(value, sizeof(value), "%lld", static_cast<long long>(integerValue));
        return value;
    }
    if (kind == PluginPropertyKind::Float && properties->GetFloatProperty(object, property, &floatingPoint))
    {
        std::snprintf(value, sizeof(value), "%.3f", floatingPoint);
        return value;
    }
    if (kind == PluginPropertyKind::Enum && ReadEnumProperty(object, property, &integerValue))
    {
        std::snprintf(value, sizeof(value), "%lld", static_cast<long long>(integerValue));
        return value;
    }
    return "unsupported";
}

#endif

/** Reports the exact exterior panel identity and its unchanged native transaction fields. */
void FE1Diagnostics::ObserveAccessPanel(SDK::AActor* panel, const std::string& className)
{
    Logf("exterior panel BeginPlay class = %s, actor = %s", className.c_str(), panel->GetFullName().c_str());
    ReportCurrentWorldMatch(panel, "exterior panel");
    WritePropertyLine(panel, "ItemNeededToUnlock", "panel ItemNeededToUnlock");
    WritePropertyLine(panel, "bWasActivated", "panel bWasActivated");
    WritePropertyLine(panel, "State", "panel State");
    WritePropertyLine(panel, "Recipe", "panel Recipe");
    WriteLine("panel interaction and Power Cell transaction are observed only; Replay does not modify them");
}

/** Resolves an actor's world through the mapped native level relationship. */
SDK::UWorld* FE1Diagnostics::ResolveActorWorld(SDK::AActor* actor) const
{
    if (actor == nullptr)
    {
        return nullptr;
    }

    SDK::ULevel* level = actor->GetLevel();
    if (level == nullptr)
    {
        return nullptr;
    }

    return *NativeApi::Functions().Mapped.LevelOwningWorld.In(level);
}

/** Compares the supplied actor's world with GWorld without invoking net-mode discovery. */
void FE1Diagnostics::ReportCurrentWorldMatch(SDK::AActor* actor, const char* label) const
{
    if (_self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr)
    {
        Logf("%s world comparison unavailable: ModLoader engine interface missing", label);
        return;
    }

    SDK::UWorld* actorWorld = ResolveActorWorld(actor);
    SDK::UWorld* currentWorld = FacilityInspection::CurrentWorld(_self);
    if (actorWorld == nullptr || currentWorld == nullptr)
    {
        Logf("%s current world match unavailable: actor world or GWorld is null", label);
        return;
    }

    const bool isCurrentWorld = actorWorld == currentWorld;
    Logf("%s currentWorldMatch = %s, net mode omitted", label, isCurrentWorld ? "yes" : "no");
}

/** Prints a reflected scalar or object property, omitting unsupported container formats. */
void FE1Diagnostics::WritePropertyLine(void* object, const char* propertyName, const char* label) const
{
    PluginPropertyHandle property = FindProperty(object, propertyName);
    if (property == nullptr)
    {
        return;
    }

    const PluginPropertyKind kind = _self->hooks->ObjectProperties->GetPropertyKind(property);
    bool boolValue = false;
    int64_t integerValue = 0;
    double floatingPoint = 0.0;
    if (kind == PluginPropertyKind::Bool && _self->hooks->ObjectProperties->GetBoolProperty(object, property, &boolValue))
    {
        Logf("%s = %s", label, boolValue ? "true" : "false");
        return;
    }

    if (kind == PluginPropertyKind::Int && _self->hooks->ObjectProperties->GetIntProperty(object, property, &integerValue))
    {
        Logf("%s = %lld", label, static_cast<long long>(integerValue));
        return;
    }

    if (kind == PluginPropertyKind::Float && _self->hooks->ObjectProperties->GetFloatProperty(object, property, &floatingPoint))
    {
        Logf("%s = %.3f", label, floatingPoint);
        return;
    }

    if (kind == PluginPropertyKind::Enum && ReadEnumProperty(object, property, &integerValue))
    {
        Logf("%s = %lld", label, static_cast<long long>(integerValue));
        return;
    }

    if (kind == PluginPropertyKind::Object)
    {
        void* referencedObject = nullptr;
        if (_self->hooks->ObjectProperties->GetObjectProperty(object, property, &referencedObject))
        {
            const std::string referenceName = referencedObject != nullptr
                ? static_cast<SDK::UObject*>(referencedObject)->GetFullName()
                : "<null>";
            Logf("%s = %s", label, referenceName.c_str());
            return;
        }
    }

    Logf("%s unsupported reflected type", label);
}

/** Resolves one property by walking only the supplied object's reflected class hierarchy. */
PluginPropertyHandle FE1Diagnostics::FindProperty(void* object, const char* propertyName) const
{
    if (_self == nullptr || _self->hooks == nullptr || _self->hooks->ObjectProperties == nullptr || object == nullptr)
    {
        return nullptr;
    }

    return _self->hooks->ObjectProperties->FindPropertyOnObject(object, propertyName);
}

/** Reads a direct reflected object reference from the supplied live object. */
bool FE1Diagnostics::ReadObject(void* object, const char* propertyName, void** value) const
{
    PluginPropertyHandle property = FindProperty(object, propertyName);
    return property != nullptr && _self->hooks->ObjectProperties->GetObjectProperty(object, property, value);
}

/** Formats a direct reflected object reference without retaining it. */
std::string FE1Diagnostics::ReadObjectName(void* object, const char* propertyName) const
{
    void* referencedObject = nullptr;
    if (!ReadObject(object, propertyName, &referencedObject) || referencedObject == nullptr)
    {
        return {};
    }

    return static_cast<SDK::UObject*>(referencedObject)->GetName();
}

/** Reads a reflected enum storage value using its declared property width. */
bool FE1Diagnostics::ReadEnumProperty(void* object, PluginPropertyHandle property, int64_t* value) const
{
    if (object == nullptr || property == nullptr || value == nullptr)
    {
        return false;
    }

    const size_t size = _self->hooks->ObjectProperties->GetPropertySize(property);
    void* raw = _self->hooks->ObjectProperties->GetPropertyRawPtr(object, property);
    if (raw == nullptr)
    {
        return false;
    }

    if (size == sizeof(uint8_t))
    {
        *value = *static_cast<uint8_t*>(raw);
        return true;
    }

    if (size == sizeof(uint16_t))
    {
        *value = *static_cast<uint16_t*>(raw);
        return true;
    }

    if (size == sizeof(uint32_t))
    {
        *value = *static_cast<uint32_t*>(raw);
        return true;
    }

    if (size == sizeof(uint64_t))
    {
        *value = static_cast<int64_t>(*static_cast<uint64_t*>(raw));
        return true;
    }

    return false;
}

/** Writes a single unprefixed message through the ModLoader logging macro. */
void FE1Diagnostics::WriteLine(const char* line)
{
    LOG_INFO("Replay: %s", line);
}

/** Formats one targeted diagnostic line without retaining a logging sink. */
void FE1Diagnostics::Logf(const char* format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    va_list sizingArguments;
    va_copy(sizingArguments, arguments);
    const int required = std::vsnprintf(nullptr, 0, format, sizingArguments);
    va_end(sizingArguments);
    if (required < 0)
    {
        va_end(arguments);
        return;
    }

    std::string line(static_cast<std::size_t>(required) + 1, '\0');
    std::vsnprintf(line.data(), line.size(), format, arguments);
    va_end(arguments);
    WriteLine(line.c_str());
}
}
