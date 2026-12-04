/**
 * Resolves native finished-spawner state and runs a fail-closed ordinary-spawner proof.
 * Resident actor inspection follows only the authoritative world's loaded-level arrays.
 */
#include "ReplayNativeBindings.h"
#include "ReplayFacilityBounds.h"
#include "ReplaySpawnerCatalog.h"

#include "plugin_helpers.h"

#include <algorithm>
#include <string>

#pragma push_macro("min")
#pragma push_macro("max")
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#include "MassEntity_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace
{
#ifdef MODLOADER_CLIENT_BUILD
    using IsPlayerInForgottenEngineFunction =
        bool(__fastcall*)(const SDK::ACrCharacterPlayerBase*);

    using GetMassEnemySpawnSubsystemFunction =
        SDK::UMassEnemySpawnSubsystem*(__fastcall*)(SDK::UWorld*);

    using GetMassEnemyAiHandlerSubsystemFunction =
        SDK::UMassEnemyAiHandlerSubsystem*(__fastcall*)(SDK::UWorld*);

    using GetCrAISpawnRequestSubsystemFunction =
        SDK::UCrAISpawnRequestSubsystem*(__fastcall*)(SDK::UWorld*);

    using GetMassEntitySubsystemFunction =
        SDK::UMassEntitySubsystem*(__fastcall*)(SDK::UWorld*);

    using IsMassEntityValidFunction =
        bool(__fastcall*)(void*, SDK::FMassEntityHandle);

    using UnregisterExecutedSpawnerGuidFunction =
        bool(__fastcall*)(SDK::UMassEnemySpawnSubsystem*, SDK::FGuid);

    using CrAISpawnRequestSet = SDK::TSet<UC::TPair<SDK::FCrAISpawnRequestHandle,
        SDK::FCrAISpawnRequestData>>;

    IsPlayerInForgottenEngineFunction g_isPlayerInForgottenEngine = nullptr;
    GetMassEnemySpawnSubsystemFunction g_getMassEnemySpawnSubsystem = nullptr;
    GetMassEnemyAiHandlerSubsystemFunction g_getMassEnemyAiHandlerSubsystem = nullptr;
    GetCrAISpawnRequestSubsystemFunction g_getCrAISpawnRequestSubsystem = nullptr;
    GetMassEntitySubsystemFunction g_getMassEntitySubsystem = nullptr;
    IsMassEntityValidFunction g_isMassEntityValid = nullptr;
    UnregisterExecutedSpawnerGuidFunction g_unregisterExecutedSpawnerGuid = nullptr;
    std::int32_t g_liveFinishedSpawnerGuidsOffset = -1;
    std::uint32_t g_liveFinishedSpawnerGuidsSize = 0;
    PluginFieldCandidate g_liveFinishedSpawnerGuidRows[]{
        { 130045, 0x90, 0x50, 0, nullptr }
    };
    PluginFieldCandidate g_massEntityManagerRows[]{
        { 130045, 0x38, 0x10, 0, nullptr }
    };
    std::int32_t g_handlerSpawnersOffset = -1;
    std::uint32_t g_handlerSpawnersSize = 0;
    std::int32_t g_massEntityManagerOffset = -1;
    std::uint32_t g_massEntityManagerFieldSize = 0;
    std::int32_t g_spawnRequestsOffset = -1;
    std::uint32_t g_spawnRequestsSize = 0;
    PluginFieldCandidate g_spawnRequestsRows[]{
        { 130045, 0x30, sizeof(CrAISpawnRequestSet), 0, nullptr }
    };
#endif
}

IPluginSelf* ReplayNativeBindings::_self = nullptr;
bool ReplayNativeBindings::_nativeBindingsResolved = false;
bool ReplayNativeBindings::_saveLoadRearmPending = false;
bool ReplayNativeBindings::_resetBatchAttempted = false;
bool ReplayNativeBindings::_resetBatchApplied = false;
bool ReplayNativeBindings::_runtimeEvaluationQueued = false;
SDK::UWorld* ReplayNativeBindings::_pendingRearmWorld = nullptr;
SDK::UWorld* ReplayNativeBindings::_eligibleWorld = nullptr;
SDK::UWorld* ReplayNativeBindings::_resetBatchWorld = nullptr;
std::vector<std::array<std::uint32_t, 4>> ReplayNativeBindings::_observedSpawnerGuids{};
std::vector<std::array<std::uint32_t, 4>> ReplayNativeBindings::_resetSpawnerGuids{};

/** Sends a v72 function request to the loader's map before using the supplied fallback pattern. */
std::uintptr_t ReplayNativeBindings::ResolveNativeAddress(IPluginHookScanner* scanner,
    const IPluginSelf* self, const char* key, const char* pattern, int kind)
{
    if (scanner == nullptr || self == nullptr || key == nullptr)
    {
        return 0;
    }

    PluginScanRequest request = PLUGIN_SCAN_REQUEST_INIT;
    request.hookName = key;
    request.pattern = pattern;
    request.kind = kind;
    request.flags = PLUGIN_SCAN_FLAG_MAP_KEY;
    return scanner->Resolve(self, &request);
}

/** Resolves a callee from a uniquely matched native caller instruction. */
std::uintptr_t ReplayNativeBindings::ResolveNativeCallTarget(IPluginHookScanner* scanner,
    const IPluginSelf* self, const char* key, const char* callerPattern,
    int kind, std::int32_t callInstructionOffset)
{
    if (scanner == nullptr || self == nullptr || key == nullptr
        || callerPattern == nullptr || callInstructionOffset < 0)
    {
        return 0;
    }

    PluginScanRequest request = PLUGIN_SCAN_REQUEST_INIT;
    request.hookName = key;
    request.pattern = callerPattern;
    request.kind = kind;
    request.flags = PLUGIN_SCAN_FLAG_FOLLOW_REL32;
    request.followRel32At = callInstructionOffset;
    return scanner->Resolve(self, &request);
}

/** Resolves one versioned native member or class-size request with v72 scanner fields. */
bool ReplayNativeBindings::ResolveNativeField(IPluginHookScanner* scanner,
    const IPluginSelf* self, const char* key, const char* className, const char* member,
    std::uint32_t flags, std::uint32_t size, std::int32_t builtOffset,
    const PluginFieldCandidate* candidates, std::uint32_t candidateCount,
    std::int32_t* offset, std::uint32_t* resolvedSize)
{
    if (scanner == nullptr || self == nullptr || key == nullptr || className == nullptr
        || offset == nullptr || resolvedSize == nullptr)
    {
        return false;
    }

    PluginFieldRequest request = PLUGIN_FIELD_REQUEST_INIT;
    request.key = key;
    request.className = className;
    request.member = member;
    request.flags = flags;
    request.size = size;
    request.builtCL = PLUGIN_GAME_BUILT_CL;
    request.builtOffset = builtOffset;
    request.candidates = candidates;
    request.candidateCount = candidateCount;
    PluginFieldResult result{};
    if (!scanner->ResolveField(self, &request, &result))
    {
        return false;
    }

    *offset = result.offset;
    *resolvedSize = result.size;
    return true;
}

/** Resolves the handler, manager, and entity validity contracts for Client preflight. */
bool ReplayNativeBindings::ResolveMassAdmissionBindings(IPluginSelf* self,
    IPluginHookScanner* scanner)
{
#ifdef MODLOADER_CLIENT_BUILD
    g_getMassEnemyAiHandlerSubsystem = reinterpret_cast<GetMassEnemyAiHandlerSubsystemFunction>(
        ResolveNativeCallTarget(scanner, self,
            "UWorld::GetSubsystem<UMassEnemyAiHandlerSubsystem>",
            "48 89 5C 24 10 56 48 83 EC 20 0F B6 F2 48 8B D9 E8 ?? ?? ?? ?? 83 F8 03 74 ?? 80 BB 38 04 00 00 0A 75 ?? 48 8B CB 48 89 7C 24 30 E8 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 74 ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B D0 44 0F B6 C6 48 8B CF E8",
            PLUGIN_SCAN_FUNCTION_START, 0x33));
    g_getMassEntitySubsystem = reinterpret_cast<GetMassEntitySubsystemFunction>(
        ResolveNativeAddress(scanner, self,
            "UWorld::GetSubsystem<UMassEntitySubsystem>", nullptr,
            PLUGIN_SCAN_FUNCTION_START));
    g_isMassEntityValid = reinterpret_cast<IsMassEntityValidFunction>(
        ResolveNativeAddress(scanner, self, "FMassEntityManager::IsEntityValid",
            nullptr, PLUGIN_SCAN_FUNCTION_START));
    const bool handlerMapResolved = ResolveNativeField(scanner, self,
        "UMassEnemyAiHandlerSubsystem::Spawners", "UMassEnemyAiHandlerSubsystem",
        "Spawners", PLUGIN_FIELD_FLAG_NONE,
        sizeof(SDK::TMap<SDK::FGuid, SDK::FMassEntityHandle>), 0x30,
        nullptr, 0, &g_handlerSpawnersOffset, &g_handlerSpawnersSize);
    const bool massEntityManagerResolved = ResolveNativeField(scanner, self,
        "UMassEntitySubsystem::EntityManager", "UMassEntitySubsystem", "EntityManager",
        PLUGIN_FIELD_NATIVE, 0x10, 0x38, g_massEntityManagerRows, 1,
        &g_massEntityManagerOffset, &g_massEntityManagerFieldSize);
    return g_getMassEnemyAiHandlerSubsystem != nullptr
        && g_getMassEntitySubsystem != nullptr && g_isMassEntityValid != nullptr
        && handlerMapResolved && g_handlerSpawnersOffset >= 0
        && g_handlerSpawnersSize == sizeof(SDK::TMap<SDK::FGuid, SDK::FMassEntityHandle>)
        && massEntityManagerResolved && g_massEntityManagerOffset >= 0
        && g_massEntityManagerFieldSize == 0x10;
#else
    (void)self;
    (void)scanner;
    return true;
#endif
}

/** Resolves the authoritative request queue accessor and matched native set layout. */
bool ReplayNativeBindings::ResolvePendingRequestBindings(IPluginSelf* self,
    IPluginHookScanner* scanner)
{
#ifdef MODLOADER_CLIENT_BUILD
    g_getCrAISpawnRequestSubsystem = reinterpret_cast<GetCrAISpawnRequestSubsystemFunction>(
        ResolveNativeCallTarget(scanner, self,
            "UWorld::GetSubsystem<UCrAISpawnRequestSubsystem>",
            "4C 89 4C 24 20 4C 89 44 24 18 48 89 54 24 10 55 53 56 57 41 54 41 56 41 57 48 8D AC 24 70 FC FF FF 48 81 EC 90 04 00 00 44 0F 29 B4 24 00 04 00 00 48 8B D9 F2 44 0F 10 B2 38 08 00 00 48 8B CA 66 45 0F 5A F6 4D 8B F9 49 8B F0 4C 8B F2 E8 ?? ?? ?? ?? 49 8B CE 48 8B F8 E8",
            PLUGIN_SCAN_FUNCTION_START, 0x59));
    const bool requestSetResolved = ResolveNativeField(scanner, self,
        "UCrAISpawnRequestSubsystem::Requests", "UCrAISpawnRequestSubsystem",
        "Requests", PLUGIN_FIELD_NATIVE, sizeof(CrAISpawnRequestSet), 0x30,
        g_spawnRequestsRows, 1, &g_spawnRequestsOffset, &g_spawnRequestsSize);
    return g_getCrAISpawnRequestSubsystem != nullptr && requestSetResolved
        && g_spawnRequestsOffset >= 0
        && g_spawnRequestsSize == sizeof(CrAISpawnRequestSet);
#else
    (void)self;
    (void)scanner;
    return true;
#endif
}

/** Resolves native enemy completion state and its original removal operation. */
bool ReplayNativeBindings::ResolveOrdinarySpawnerBindings(IPluginSelf* self,
    IPluginHookScanner* scanner)
{
#ifdef MODLOADER_CLIENT_BUILD
    // Keep the first class-specific static-class call fixed; the generic template body matches 135 instantiations.
    g_getMassEnemySpawnSubsystem = reinterpret_cast<GetMassEnemySpawnSubsystemFunction>(
        ResolveNativeAddress(scanner, self, "UWorld::GetSubsystem<UMassEnemySpawnSubsystem>",
        "48 89 5C 24 08 57 48 83 EC 20 48 8D B9 F0 09 00 00 E8 8A EF FA FF 80 3D ?? ?? ?? ?? 00 48 8B D8 74 ?? 48 85 C0 74 ?? 48 8B C8 E8 ?? ?? ?? ?? EB ?? 48 85 DB 74 ?? E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8D 50 30 48 63 40 38 3B 43 38",
            PLUGIN_SCAN_FUNCTION_START));
    g_unregisterExecutedSpawnerGuid = reinterpret_cast<UnregisterExecutedSpawnerGuidFunction>(
        ResolveNativeAddress(scanner, self,
            "UMassEnemySpawnSubsystem::UnregisterExecutedMassEnemySpawnerGuid",
        "48 89 5C 24 10 57 48 83 EC 20 8B 42 04 48 8B DA 0B 42 08 48 8B F9 0B 02 0B 42 0C 0F 84 ?? ?? ?? ?? BA 10 00 00 00 48 8B CB E8 ?? ?? ?? ?? 48 81 C7 90 00 00 00 4C 8B C3 48 8B CF 8B D0 E8 ?? ?? ?? ?? 83 F8 FF 0F 84 ?? ?? ?? ?? 8B 47 08 3B 47 34 0F 84 ?? ?? ?? ?? BA 10 00 00 00",
            PLUGIN_SCAN_FUNCTION_START));
    const bool finishedSetResolved = ResolveNativeField(scanner, self,
        "UMassEnemySpawnSubsystem::FinishedSpawnerGuids", "UMassEnemySpawnSubsystem",
        "FinishedSpawnerGuids", PLUGIN_FIELD_NATIVE, sizeof(SDK::TSet<SDK::FGuid>), 0x90,
        g_liveFinishedSpawnerGuidRows, 1, &g_liveFinishedSpawnerGuidsOffset,
        &g_liveFinishedSpawnerGuidsSize);
    return g_getMassEnemySpawnSubsystem != nullptr
        && g_unregisterExecutedSpawnerGuid != nullptr && finishedSetResolved
        && g_liveFinishedSpawnerGuidsOffset >= 0
        && g_liveFinishedSpawnerGuidsSize == sizeof(SDK::TSet<SDK::FGuid>);
#else
    (void)self;
    (void)scanner;
    return true;
#endif
}

/** Resolves required Client predicates and native mutation bindings during loader initialization. */
bool ReplayNativeBindings::ResolveRequiredBindings(IPluginSelf* self,
    IPluginHookScanner* scanner)
{
#ifdef MODLOADER_CLIENT_BUILD
    _nativeBindingsResolved = false;
    g_isPlayerInForgottenEngine = nullptr;
    g_getMassEnemySpawnSubsystem = nullptr;
    g_getMassEnemyAiHandlerSubsystem = nullptr;
    g_getCrAISpawnRequestSubsystem = nullptr;
    g_getMassEntitySubsystem = nullptr;
    g_isMassEntityValid = nullptr;
    g_unregisterExecutedSpawnerGuid = nullptr;
    g_liveFinishedSpawnerGuidsOffset = -1;
    g_liveFinishedSpawnerGuidsSize = 0;
    g_handlerSpawnersOffset = -1;
    g_handlerSpawnersSize = 0;
    g_massEntityManagerOffset = -1;
    g_massEntityManagerFieldSize = 0;
    g_spawnRequestsOffset = -1;
    g_spawnRequestsSize = 0;
    if (self == nullptr || scanner == nullptr)
    {
        return false;
    }

    g_isPlayerInForgottenEngine = reinterpret_cast<IsPlayerInForgottenEngineFunction>(
        ResolveNativeAddress(scanner, self, "ACrCharacterPlayerBase::IsPlayerInForgottenEngine",
            nullptr, PLUGIN_SCAN_FUNCTION_START));
    const bool massAdmissionBindingsResolved = ResolveMassAdmissionBindings(self, scanner);
    const bool requestBindingsResolved = ResolvePendingRequestBindings(self, scanner);
    const bool spawnerBindingsResolved = ResolveOrdinarySpawnerBindings(self, scanner);
    _nativeBindingsResolved = g_isPlayerInForgottenEngine != nullptr
        && spawnerBindingsResolved && massAdmissionBindingsResolved
        && requestBindingsResolved;
    return _nativeBindingsResolved;
#else
    (void)self;
    (void)scanner;
    _nativeBindingsResolved = true;
    return true;
#endif
}

/** Caches ModLoader's current-world accessor after runtime interfaces are assigned. */
bool ReplayNativeBindings::InitializeRuntime(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
        || self->hooks->Engine->GetSdkGlobals == nullptr
        || self->hooks->Engine->PostToGameThread == nullptr
        || self->hooks->Engine->IsGameThread == nullptr || !_nativeBindingsResolved)
    {
        return false;
    }

#ifdef MODLOADER_CLIENT_BUILD
    if (g_isPlayerInForgottenEngine == nullptr)
    {
        return false;
    }
#endif

    _self = self;
    return true;
}

/** Clears transient world eligibility and the one required Client function pointer. */
void ReplayNativeBindings::Shutdown()
{
    CancelSaveLoadRearm(nullptr);
    _self = nullptr;
#ifdef MODLOADER_CLIENT_BUILD
    g_isPlayerInForgottenEngine = nullptr;
    g_getMassEnemySpawnSubsystem = nullptr;
    g_getMassEnemyAiHandlerSubsystem = nullptr;
    g_getCrAISpawnRequestSubsystem = nullptr;
    g_getMassEntitySubsystem = nullptr;
    g_isMassEntityValid = nullptr;
    g_unregisterExecutedSpawnerGuid = nullptr;
    g_handlerSpawnersOffset = -1;
    g_handlerSpawnersSize = 0;
    g_massEntityManagerOffset = -1;
    g_massEntityManagerFieldSize = 0;
    g_spawnRequestsOffset = -1;
    g_spawnRequestsSize = 0;
#endif
    _nativeBindingsResolved = false;
}

/** Marks this save's current world for one completed-state admission check. */
void ReplayNativeBindings::MarkSaveLoadRearmPending()
{
#ifdef MODLOADER_CLIENT_BUILD
    SDK::UWorld* currentWorld = CurrentWorld();
    if (_resetBatchAttempted && _resetBatchWorld == currentWorld)
    {
        LOG_INFO("Replay: FE ordinary-spawner proof already attempted for this loaded world");
        return;
    }

    _eligibleWorld = nullptr;
    _observedSpawnerGuids.clear();
    _resetBatchAttempted = false;
    _resetBatchApplied = false;
    _resetBatchWorld = nullptr;
    _resetSpawnerGuids.clear();
    _pendingRearmWorld = currentWorld;
    _saveLoadRearmPending = _pendingRearmWorld != nullptr;
    if (_saveLoadRearmPending)
    {
        LOG_INFO("Replay: FE ordinary-spawner proof request pending experience initialization");
    }
    else
    {
        LOG_WARN("Replay: FE ordinary-spawner proof not admitted; current world unavailable");
    }
#endif
}

/** Queues one evaluation after native experience restoration on ModLoader's game thread. */
void ReplayNativeBindings::StartPendingSaveLoadRearm()
{
#ifdef MODLOADER_CLIENT_BUILD
    if (!_saveLoadRearmPending || _runtimeEvaluationQueued || _self == nullptr
        || _self->hooks == nullptr || _self->hooks->Engine == nullptr
        || _self->hooks->Engine->PostToGameThread == nullptr)
    {
        return;
    }

    _runtimeEvaluationQueued = true;
    _self->hooks->Engine->PostToGameThread(RunPendingSaveLoadEvaluation, nullptr);
#endif
}

/** Receives ModLoader's game-thread continuation without retaining a callback-owned world. */
void ReplayNativeBindings::RunPendingSaveLoadEvaluation(void* context)
{
    (void)context;
#ifdef MODLOADER_CLIENT_BUILD
    _runtimeEvaluationQueued = false;
    if (_self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
        || _self->hooks->Engine->IsGameThread == nullptr
        || !_self->hooks->Engine->IsGameThread())
    {
        LOG_WARN("Replay: FE reset preflight denied; game-thread continuation was not authoritative");
        return;
    }

    EvaluatePendingSaveLoad();
#endif
}

/** Consumes the matching request and invokes the reset's callback-independent entry point. */
void ReplayNativeBindings::EvaluatePendingSaveLoad()
{
#ifdef MODLOADER_CLIENT_BUILD
    if (!_saveLoadRearmPending)
    {
        return;
    }

    SDK::UWorld* requestedWorld = _pendingRearmWorld;
    _saveLoadRearmPending = false;
    _pendingRearmWorld = nullptr;
    if (requestedWorld == nullptr || requestedWorld != CurrentWorld())
    {
        LOG_WARN("Replay: FE save-load admission discarded; authoritative world changed");
        return;
    }

    ResetOrdinarySpawnerBatch(requestedWorld);
#endif
}

/** Runs the clean unloaded-spawner proof once for one authoritative world. */
bool ReplayNativeBindings::ResetOrdinarySpawnerBatch(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (!AdmitOrdinarySpawnerBatch(world))
    {
        return false;
    }

    SDK::UMassEnemySpawnSubsystem* subsystem = nullptr;
    void* finishedSpawnerGuids = nullptr;
    std::size_t matchingBefore = 0;
    std::vector<std::array<std::uint32_t, 4>> selectedGuids;
    std::vector<std::array<std::uint32_t, 4>> unrelatedBefore;
    if (!PrepareOrdinarySpawnerBatch(world, &subsystem, &finishedSpawnerGuids,
        &matchingBefore, &selectedGuids, &unrelatedBefore))
    {
        return false;
    }

    if (!PreflightOrdinarySpawnerBatch(world, matchingBefore, selectedGuids))
    {
        return false;
    }

    _resetBatchApplied = ApplyAdmittedReset(world, subsystem, finishedSpawnerGuids,
        selectedGuids, unrelatedBefore);
    return _resetBatchApplied;
#else
    (void)world;
    return false;
#endif
}

/** Captures the authoritative subsystem and all target/preservation values for this batch. */
bool ReplayNativeBindings::PrepareOrdinarySpawnerBatch(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem** subsystem, void** finishedSpawnerGuids,
    std::size_t* matchingBefore,
    std::vector<std::array<std::uint32_t, 4>>* selectedGuids,
    std::vector<std::array<std::uint32_t, 4>>* unrelatedGuids)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (subsystem == nullptr || finishedSpawnerGuids == nullptr || matchingBefore == nullptr
        || selectedGuids == nullptr || unrelatedGuids == nullptr
        || g_getMassEnemySpawnSubsystem == nullptr)
    {
        LOG_WARN("Replay: reset preflight denied; authoritative subsystem binding unavailable");
        return false;
    }

    *subsystem = g_getMassEnemySpawnSubsystem(world);
    if (*subsystem == nullptr || !ReadFinishedSpawnerGuids(*subsystem, finishedSpawnerGuids)
        || !CaptureFinishedGuidBatch(*finishedSpawnerGuids, matchingBefore,
            selectedGuids, unrelatedGuids))
    {
        LOG_WARN("Replay: reset preflight denied; authoritative live finished set layout or snapshot unavailable");
        return false;
    }

    LOG_INFO("Replay: ordinary catalog entries considered=%llu; matching live finished records before=%llu",
        static_cast<unsigned long long>(ReplaySpawnerCatalog::OrdinaryNonFinaleCount),
        static_cast<unsigned long long>(*matchingBefore));
    if (*matchingBefore != 0)
    {
        return true;
    }

    ReportEmptyFinishedSpawnerBatch(world);
    return false;
#else
    (void)world;
    (void)subsystem;
    (void)finishedSpawnerGuids;
    (void)matchingBefore;
    (void)selectedGuids;
    (void)unrelatedGuids;
    return false;
#endif
}

/** Reports unchanged progression when there are no selected records to remove. */
void ReplayNativeBindings::ReportEmptyFinishedSpawnerBatch(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    bool globalActive = false;
    auto* gameState = static_cast<SDK::ACrGameStateBase*>(world->GameState);
    const bool completionKnown = IsForgottenEngineActive(gameState, &globalActive);
    const int32_t radiation = gameState != nullptr
        && gameState->MapMenuDataReplicationHelper != nullptr
        ? gameState->MapMenuDataReplicationHelper->CurrentRadiationLevelReplicated : -1;
    LOG_INFO("Replay: reset preflight not applicable; no selected live finished records; global completion=%s radiation=%d",
        completionKnown && globalActive ? "Active" : "unknown-or-not-active", radiation);
    LOG_INFO("Replay: reset records removed=0 remaining=0 unrelated-finished-records unchanged=yes; global completion/radiation before/after=%s/%s and %d/%d",
        completionKnown && globalActive ? "Active" : "unknown-or-not-active",
        completionKnown && globalActive ? "Active" : "unknown-or-not-active",
        radiation, radiation);
    LOG_INFO("Replay: ordinary-spawner proof not performed; no catalog GUID has a live finished record");
#endif
}

/** Enforces one attempt per authoritative world and the evidence-backed save admission. */
bool ReplayNativeBindings::AdmitOrdinarySpawnerBatch(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || world != CurrentWorld()
        || (_resetBatchAttempted && _resetBatchWorld == world))
    {
        return false;
    }

    _resetBatchAttempted = true;
    _resetBatchWorld = world;
    if (_self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
        || _self->hooks->Engine->IsGameThread == nullptr || !_self->hooks->Engine->IsGameThread())
    {
        LOG_WARN("Replay: reset preflight denied; authoritative game-thread continuation unavailable");
        return false;
    }

    if (!IsCompletedSaveEligible(world))
    {
        return false;
    }

    if (g_getMassEnemySpawnSubsystem == nullptr || g_unregisterExecutedSpawnerGuid == nullptr)
    {
        LOG_WARN("Replay: reset preflight denied; subsystem accessor or native per-GUID unregister binding is unavailable");
        return false;
    }

    _eligibleWorld = world;
    return true;
#else
    (void)world;
    return false;
#endif
}

/** Captures catalog targets from live runtime state and every unrelated finished identity. */
bool ReplayNativeBindings::CaptureFinishedGuidBatch(const void* finishedSpawnerGuids,
    std::size_t* matchingBefore,
    std::vector<std::array<std::uint32_t, 4>>* selectedGuids,
    std::vector<std::array<std::uint32_t, 4>>* unrelatedGuids)
{
    if (finishedSpawnerGuids == nullptr || matchingBefore == nullptr
        || selectedGuids == nullptr || unrelatedGuids == nullptr)
    {
        return false;
    }

    *matchingBefore = CountFinishedCatalogGuids(finishedSpawnerGuids);
    *unrelatedGuids = SnapshotUnrelatedFinishedGuids(finishedSpawnerGuids);
    const auto* liveSet = static_cast<const SDK::TSet<SDK::FGuid>*>(finishedSpawnerGuids);
    for (const SDK::FGuid& guid : *liveSet)
    {
        const std::array<std::uint32_t, 4> words{
            static_cast<std::uint32_t>(guid.A), static_cast<std::uint32_t>(guid.B),
            static_cast<std::uint32_t>(guid.C), static_cast<std::uint32_t>(guid.D)};
        if (ReplaySpawnerCatalog::ContainsGuid(words[0], words[1], words[2], words[3]))
        {
            selectedGuids->push_back(words);
        }
    }

    return selectedGuids->size() == *matchingBefore;
}

/** Applies the verified native mutation and retains its exact GUIDs for later observation. */
bool ReplayNativeBindings::ApplyAdmittedReset(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& unrelatedGuids)
{
#ifdef MODLOADER_CLIENT_BUILD
    _resetSpawnerGuids = selectedGuids;
    bool globalActive = false;
    const bool completionKnown = IsForgottenEngineActive(
        static_cast<SDK::ACrGameStateBase*>(world->GameState), &globalActive);
    auto* gameState = static_cast<SDK::ACrGameStateBase*>(world->GameState);
    const int32_t radiation = gameState != nullptr
        && gameState->MapMenuDataReplicationHelper != nullptr
        ? gameState->MapMenuDataReplicationHelper->CurrentRadiationLevelReplicated : -1;
    if (!completionKnown || !globalActive || radiation < 0)
    {
        LOG_WARN("Replay: reset preflight denied; global Active or radiation before-state is unknown");
        return false;
    }

    return ApplyFinishedSpawnerReset(world, subsystem, finishedSpawnerGuids,
        selectedGuids, unrelatedGuids, completionKnown && globalActive, radiation);
#else
    (void)world;
    (void)subsystem;
    (void)finishedSpawnerGuids;
    (void)selectedGuids;
    (void)unrelatedGuids;
    return false;
#endif
}

/** Resolves the selected world's live finished set through the verified +0x90 member row. */
bool ReplayNativeBindings::ReadFinishedSpawnerGuids(SDK::UMassEnemySpawnSubsystem* subsystem,
    void** finishedSpawnerGuids)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (subsystem == nullptr || finishedSpawnerGuids == nullptr
        || g_liveFinishedSpawnerGuidsOffset < 0
        || g_liveFinishedSpawnerGuidsSize != sizeof(SDK::TSet<SDK::FGuid>))
    {
        return false;
    }

    *finishedSpawnerGuids = reinterpret_cast<std::uint8_t*>(subsystem)
        + g_liveFinishedSpawnerGuidsOffset;
    return true;
#else
    (void)subsystem;
    (void)finishedSpawnerGuids;
    return false;
#endif
}

/** Counts only verified ordinary identities in the authoritative live set. */
std::size_t ReplayNativeBindings::CountFinishedCatalogGuids(const void* finishedSpawnerGuids)
{
    if (finishedSpawnerGuids == nullptr)
    {
        return 0;
    }

    const auto* liveSet = static_cast<const SDK::TSet<SDK::FGuid>*>(finishedSpawnerGuids);
    std::size_t count = 0;
    for (const SDK::FGuid& guid : *liveSet)
    {
        if (ReplaySpawnerCatalog::ContainsGuid(static_cast<std::uint32_t>(guid.A),
            static_cast<std::uint32_t>(guid.B), static_cast<std::uint32_t>(guid.C),
            static_cast<std::uint32_t>(guid.D)))
        {
            ++count;
        }
    }

    return count;
}

/** Admits only a resident-free ordinary batch with no native spawner work. */
bool ReplayNativeBindings::PreflightOrdinarySpawnerBatch(SDK::UWorld* world,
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

/** Requires all selected actors to be absent from their currently resident facility cells. */
bool ReplayNativeBindings::ConfirmNoResidentCatalogActors(SDK::UWorld* world,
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
bool ReplayNativeBindings::ConfirmNoNativeSpawnerWork(SDK::UWorld* world,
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
bool ReplayNativeBindings::CanInspectOrdinarySpawnerBatch(SDK::UWorld* world,
    std::size_t matchingFinishedRecords,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || world != CurrentWorld()
        || _self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
        || _self->hooks->Engine->IsGameThread == nullptr || !_self->hooks->Engine->IsGameThread())
    {
        LOG_WARN("Replay: reset preflight denied; current authoritative game-thread world check failed");
        return false;
    }

    if (matchingFinishedRecords == 0 || selectedGuids.empty()
        || selectedGuids.size() != matchingFinishedRecords)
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

/** Checks selected registrations and handle validity in the live handler map. */
bool ReplayNativeBindings::InspectRegisteredSpawnerEntities(SDK::UWorld* world,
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
bool ReplayNativeBindings::InspectPendingSpawnRequests(SDK::UWorld* world,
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

/** Resolves the selected world's opaque request set through matched native layout. */
bool ReplayNativeBindings::ReadLiveSpawnRequestSet(SDK::UWorld* world, void** requestSet)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || requestSet == nullptr
        || g_getCrAISpawnRequestSubsystem == nullptr || g_spawnRequestsOffset < 0
        || g_spawnRequestsSize != sizeof(CrAISpawnRequestSet))
    {
        return false;
    }

    SDK::UCrAISpawnRequestSubsystem* subsystem = g_getCrAISpawnRequestSubsystem(world);
    if (subsystem == nullptr)
    {
        return false;
    }

    *requestSet = reinterpret_cast<std::uint8_t*>(subsystem) + g_spawnRequestsOffset;
    return true;
#else
    (void)world;
    (void)requestSet;
    return false;
#endif
}

/** Counts selected spawner GUIDs without consuming or changing queued requests. */
std::size_t ReplayNativeBindings::CountPendingSelectedRequests(const void* requestSet,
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
bool ReplayNativeBindings::ReadLiveSpawnerMap(SDK::UWorld* world, void** spawners)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || spawners == nullptr
        || g_getMassEnemyAiHandlerSubsystem == nullptr || g_handlerSpawnersOffset < 0
        || g_handlerSpawnersSize != sizeof(SDK::TMap<SDK::FGuid, SDK::FMassEntityHandle>))
    {
        return false;
    }

    SDK::UMassEnemyAiHandlerSubsystem* handlerSubsystem =
        g_getMassEnemyAiHandlerSubsystem(world);
    if (handlerSubsystem == nullptr)
    {
        return false;
    }

    *spawners = reinterpret_cast<std::uint8_t*>(handlerSubsystem)
        + g_handlerSpawnersOffset;
    return true;
#else
    (void)world;
    (void)spawners;
    return false;
#endif
}

/** Reads the manager pointer from the validated world Mass entity subsystem field. */
bool ReplayNativeBindings::ReadWorldMassEntityManager(SDK::UWorld* world,
    void** entityManager)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || entityManager == nullptr || g_getMassEntitySubsystem == nullptr
        || g_massEntityManagerOffset < 0 || g_massEntityManagerFieldSize != 0x10)
    {
        return false;
    }

    SDK::UMassEntitySubsystem* subsystem = g_getMassEntitySubsystem(world);
    if (subsystem == nullptr)
    {
        return false;
    }

    const auto* managerField = reinterpret_cast<const void*>(
        reinterpret_cast<const std::uint8_t*>(subsystem) + g_massEntityManagerOffset);
    *entityManager = *static_cast<void* const*>(managerField);
    return *entityManager != nullptr;
#else
    (void)world;
    (void)entityManager;
    return false;
#endif
}

/** Counts selected handler entries and validates each mapped Mass handle. */
void ReplayNativeBindings::CountSelectedSpawnerEntityStates(const void* spawners,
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

        if (g_isMassEntityValid(entityManager, entry.Value()))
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

/** Inspects only ULevel::Actors reached from the authoritative world's loaded-level array. */
bool ReplayNativeBindings::InspectCatalogActorResidency(SDK::UWorld* world,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    std::size_t* residentCatalogActors)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || residentCatalogActors == nullptr || _self == nullptr
        || _self->hooks == nullptr || _self->hooks->ObjectProperties == nullptr
        || world->Levels.Num() == 0)
    {
        return false;
    }

    *residentCatalogActors = 0;
    for (SDK::ULevel* level : world->Levels)
    {
        if (level == nullptr || level->Outer == nullptr)
        {
            return false;
        }

        const std::string levelPackageName = level->Outer->Name.ToString();
        if (!ReplaySpawnerCatalog::IsRelevantCookedCell(levelPackageName))
        {
            continue;
        }

        PluginPropertyHandle actorsProperty = _self->hooks->ObjectProperties->FindPropertyOnObject(level, "Actors");
        if (actorsProperty == nullptr
            || _self->hooks->ObjectProperties->GetPropertyKind(actorsProperty) != PluginPropertyKind::Array
            || _self->hooks->ObjectProperties->GetPropertySize(actorsProperty)
                != sizeof(UC::TArray<SDK::AActor*>))
        {
            return false;
        }

        const void* rawActors = _self->hooks->ObjectProperties->GetPropertyRawPtr(level, actorsProperty);
        if (rawActors == nullptr
            || !InspectOneResidentLevelActors(rawActors, selectedGuids, residentCatalogActors))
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
bool ReplayNativeBindings::InspectOneResidentLevelActors(const void* actorsArray,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    std::size_t* residentCatalogActors)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actorsArray == nullptr || residentCatalogActors == nullptr)
    {
        return false;
    }

    const auto* actors = static_cast<const UC::TArray<SDK::AActor*>*>(actorsArray);
    for (int32_t index = 0; index < actors->Num(); ++index)
    {
        SDK::AActor* actor = actors->operator[](index);
        if (!IsActorClass(actor, "CrAISpawner"))
        {
            continue;
        }

        SDK::FGuid spawnerGuid{};
        if (!ReadSpawnerGuid(static_cast<SDK::ACrAISpawner*>(actor), &spawnerGuid))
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
    (void)actorsArray;
    (void)selectedGuids;
    (void)residentCatalogActors;
    return false;
#endif
}

/** Captures the unrelated live finished identities for same-batch preservation verification. */
std::vector<std::array<std::uint32_t, 4>> ReplayNativeBindings::SnapshotUnrelatedFinishedGuids(
    const void* finishedSpawnerGuids)
{
    std::vector<std::array<std::uint32_t, 4>> unrelatedGuids;
    if (finishedSpawnerGuids == nullptr)
    {
        return unrelatedGuids;
    }

    const auto* liveSet = static_cast<const SDK::TSet<SDK::FGuid>*>(finishedSpawnerGuids);
    for (const SDK::FGuid& guid : *liveSet)
    {
        const std::array<std::uint32_t, 4> words{
            static_cast<std::uint32_t>(guid.A), static_cast<std::uint32_t>(guid.B),
            static_cast<std::uint32_t>(guid.C), static_cast<std::uint32_t>(guid.D)};
        if (!ReplaySpawnerCatalog::ContainsGuid(words[0], words[1], words[2], words[3]))
        {
            unrelatedGuids.push_back(words);
        }
    }

    return unrelatedGuids;
}

/** Counts a copied GUID list that remains present in the authoritative live set. */
std::size_t ReplayNativeBindings::CountGuidSnapshot(const void* finishedSpawnerGuids,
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

/** Removes one coordinated target batch and verifies both target and unrelated records. */
bool ReplayNativeBindings::ApplyFinishedSpawnerReset(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& unrelatedGuids,
    bool globalActiveBefore, int32_t radiationBefore)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || world != CurrentWorld() || subsystem == nullptr
        || g_unregisterExecutedSpawnerGuid == nullptr)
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
        if (!g_unregisterExecutedSpawnerGuid(subsystem, guid))
        {
            break;
        }
        ++removed;
    }

    return VerifyFinishedSpawnerReset(world, finishedSpawnerGuids, selectedGuids,
        unrelatedGuids, removed, globalActiveBefore, radiationBefore);
#else
    (void)world;
    (void)subsystem;
    (void)finishedSpawnerGuids;
    (void)selectedGuids;
    (void)unrelatedGuids;
    (void)globalActiveBefore;
    (void)radiationBefore;
    return false;
#endif
}

/** Verifies the coordinated removal without consulting saved-data copies. */
bool ReplayNativeBindings::VerifyFinishedSpawnerReset(SDK::UWorld* world,
    void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& unrelatedGuids,
    std::size_t removed, bool globalActiveBefore, int32_t radiationBefore)
{
#ifdef MODLOADER_CLIENT_BUILD
    const std::size_t matchingRemaining = CountGuidSnapshot(finishedSpawnerGuids, selectedGuids);
    const auto* liveSet = static_cast<const SDK::TSet<SDK::FGuid>*>(finishedSpawnerGuids);
    const bool unrelatedUnchanged = CountGuidSnapshot(finishedSpawnerGuids, unrelatedGuids)
        == unrelatedGuids.size() && liveSet->Num() == unrelatedGuids.size();
    bool globalActiveAfter = false;
    const bool completionKnown = IsForgottenEngineActive(
        static_cast<SDK::ACrGameStateBase*>(world->GameState), &globalActiveAfter);
    const int32_t radiationAfter = world->GameState != nullptr
        && static_cast<SDK::ACrGameStateBase*>(world->GameState)->MapMenuDataReplicationHelper != nullptr
        ? static_cast<SDK::ACrGameStateBase*>(world->GameState)->MapMenuDataReplicationHelper->CurrentRadiationLevelReplicated
        : -1;
    LOG_INFO("Replay: native reset invocation complete; selected=%llu removed=%llu remaining=%llu unrelated-unchanged=%s FE-active-before/after=%s/%s radiation-before/after=%d/%d",
        static_cast<unsigned long long>(selectedGuids.size()), static_cast<unsigned long long>(removed),
        static_cast<unsigned long long>(matchingRemaining), unrelatedUnchanged ? "yes" : "no",
        globalActiveBefore ? "Active" : "not-Active",
        completionKnown && globalActiveAfter ? "Active" : "changed/unknown",
        radiationBefore, radiationAfter);
    return removed == selectedGuids.size() && matchingRemaining == 0 && unrelatedUnchanged
        && completionKnown && globalActiveBefore && globalActiveAfter
        && radiationBefore >= 0 && radiationBefore == radiationAfter;
#else
    (void)world;
    (void)finishedSpawnerGuids;
    (void)selectedGuids;
    (void)unrelatedGuids;
    (void)removed;
    (void)globalActiveBefore;
    (void)radiationBefore;
    return false;
#endif
}

/** Reads the current world only through ModLoader's supported SDK-global binding. */
SDK::UWorld* ReplayNativeBindings::CurrentWorld()
{
    if (_self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr
        || _self->hooks->Engine->GetSdkGlobals == nullptr)
    {
        return nullptr;
    }

    const PluginSdkGlobals* globals = _self->hooks->Engine->GetSdkGlobals();
    if (globals == nullptr || globals->gworld == 0)
    {
        return nullptr;
    }

    return *reinterpret_cast<SDK::UWorld**>(globals->gworld);
}

/** Requires authoritative global completion, a completed station record, and an empty facility. */
bool ReplayNativeBindings::IsCompletedSaveEligible(SDK::UWorld* world)
{
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>(world->GameState);
    const SDK::ENetRole role = gameState == nullptr ? SDK::ENetRole::ROLE_None : gameState->Role;
    bool globalActive = false;
    SDK::FMegamachineTimelineDeviceSaveData* stationRecord = nullptr;
    const bool completionKnown = IsForgottenEngineActive(gameState, &globalActive);
    const bool stationRecordKnown = ReadStationRecord(gameState, &stationRecord);
    const OccupancyResult occupancy = ReadLocalPlayerOccupancy(world);
    const bool standalone = world != nullptr && world->NetDriver == nullptr;
    const bool authoritative = role == SDK::ENetRole::ROLE_Authority;
    const bool stationCompleted = stationRecordKnown && stationRecord != nullptr
        && stationRecord->bWasActivated
        && stationRecord->State == SDK::ECrMegamachineDeviceState::ReadyToStart
        && stationRecord->CurrentTime > 0.0f;
    const bool eligible = standalone && gameState != nullptr && authoritative
        && completionKnown && globalActive && occupancy == OccupancyResult::Outside
        && stationCompleted;
    if (!eligible)
    {
        const char* occupancyState = occupancy == OccupancyResult::Outside ? "outside"
            : occupancy == OccupancyResult::Inside ? "inside" : "unknown";
        const int32_t stationState = stationRecord != nullptr
            ? static_cast<int32_t>(stationRecord->State) : -1;
        const float stationTime = stationRecord != nullptr ? stationRecord->CurrentTime : -1.0f;
        LOG_WARN("Replay: FE reset admission denied; standalone=%s authority=%s completion=%s occupancy=%s station-record-known=%s activated=%s state=%d time=%.3f",
            standalone ? "yes" : "no", authoritative ? "yes" : "no",
            completionKnown && globalActive ? "Active" : "unknown-or-not-active",
            occupancyState, stationRecordKnown ? "yes" : "no",
            stationRecord != nullptr && stationRecord->bWasActivated ? "yes" : "no",
            stationState, stationTime);
    }

    return eligible;
}

/** Reads global completion from the existing GameState replication helper. */
bool ReplayNativeBindings::IsForgottenEngineActive(SDK::ACrGameStateBase* gameState,
    bool* active)
{
    if (active == nullptr || gameState == nullptr
        || gameState->ForgottenEngineReplicationHelper == nullptr)
    {
        return false;
    }

    *active = gameState->ForgottenEngineReplicationHelper->ForgottenEngineState
        == SDK::ECrMegamachineState::Active;
    return true;
}

/** Uses the native FE-membership predicate on the one authoritative local player. */
ReplayNativeBindings::OccupancyResult ReplayNativeBindings::ReadLocalPlayerOccupancy(
    SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || world->OwningGameInstance == nullptr
        || world->OwningGameInstance->LocalPlayers.Num() != 1)
    {
        return OccupancyResult::Unknown;
    }

    SDK::ULocalPlayer* localPlayer = world->OwningGameInstance->LocalPlayers[0];
    SDK::APlayerController* controller = localPlayer == nullptr ? nullptr : localPlayer->PlayerController;
    SDK::APawn* pawn = controller == nullptr ? nullptr : controller->Pawn;
    if (pawn == nullptr || !IsForgottenEnginePlayerClass(pawn)
        || g_isPlayerInForgottenEngine == nullptr)
    {
        return OccupancyResult::Unknown;
    }

    const auto* player = static_cast<const SDK::ACrCharacterPlayerBase*>(pawn);
    return g_isPlayerInForgottenEngine(player)
        ? OccupancyResult::Inside
        : OccupancyResult::Outside;
#else
    (void)world;
    return OccupancyResult::Unknown;
#endif
}

/** Finds the selected timeline record without adding or recreating a save entry. */
bool ReplayNativeBindings::ReadStationRecord(SDK::ACrGameStateBase* gameState,
    SDK::FMegamachineTimelineDeviceSaveData** record)
{
    if (record == nullptr || gameState == nullptr)
    {
        return false;
    }

    SDK::FGuid stationGuid{};
    stationGuid.A = static_cast<std::int32_t>(0xF1406BABu);
    stationGuid.B = static_cast<std::int32_t>(0x4354DEA6u);
    stationGuid.C = static_cast<std::int32_t>(0x91B4FA9Fu);
    stationGuid.D = static_cast<std::int32_t>(0xE5D0CD88u);
    auto entry = gameState->MegamachineTimelineDevices.Find(stationGuid, EqualGuid);
    if (entry == end(gameState->MegamachineTimelineDevices))
    {
        return false;
    }

    *record = &entry->Value();
    return true;
}

/** Observes one native spawner after checking class, admitted world, and bounds. */
void ReplayNativeBindings::ObserveFacilitySpawnerBeginPlay(SDK::AActor* actor)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (!IsActorClass(actor, "CrAISpawner"))
    {
        return;
    }

    SDK::ULevel* actorLevel = actor->GetLevel();
    if (actorLevel == nullptr)
    {
        return;
    }

    auto* spawner = static_cast<SDK::ACrAISpawner*>(actor);
    SDK::FGuid spawnerGuid{};
    if (!ReadSpawnerGuid(spawner, &spawnerGuid))
    {
        return;
    }

    SDK::UWorld* actorWorld = actorLevel->OwningWorld;
    if (_pendingRearmWorld != nullptr && actorWorld == _pendingRearmWorld
        && ReplaySpawnerCatalog::ContainsGuid(static_cast<std::uint32_t>(spawnerGuid.A),
            static_cast<std::uint32_t>(spawnerGuid.B), static_cast<std::uint32_t>(spawnerGuid.C),
            static_cast<std::uint32_t>(spawnerGuid.D)))
    {
        RecordObservedSpawnerGuid(spawnerGuid);
    }

    if (_eligibleWorld == nullptr || _eligibleWorld != CurrentWorld()
        || actorWorld != _eligibleWorld || !IsInsideFacilityBounds(actor))
    {
        return;
    }

    ObserveUnresolvedIdentity(actor, spawnerGuid);
    ObserveResetSpawnerBeginPlay(actor, spawnerGuid);

    if (ReplaySpawnerCatalog::ContainsGuid(static_cast<std::uint32_t>(spawnerGuid.A),
        static_cast<std::uint32_t>(spawnerGuid.B), static_cast<std::uint32_t>(spawnerGuid.C),
        static_cast<std::uint32_t>(spawnerGuid.D)) && !HasObservedSpawnerGuid(spawnerGuid))
    {
        RecordObservedSpawnerGuid(spawnerGuid);
    }
#else
    (void)actor;
#endif
}

/** Logs the exact unresolved B vent and unattributed GUID as independent observations. */
void ReplayNativeBindings::ObserveUnresolvedIdentity(SDK::AActor* actor,
    const SDK::FGuid& spawnerGuid)
{
    const std::string actorName = actor->GetName();
    const bool isUnresolvedBVent = actorName.find(
        "BP_FE_MAILS_B_Vent_C_UAID_D85ED32CC0E6A92F02") != std::string::npos
        && actorName.find("_1167850435") != std::string::npos;
    SDK::FGuid unresolvedObservedGuid{};
    unresolvedObservedGuid.A = static_cast<std::int32_t>(0x0946DCBFu);
    unresolvedObservedGuid.B = static_cast<std::int32_t>(0x419A5747u);
    unresolvedObservedGuid.C = static_cast<std::int32_t>(0x504321A5u);
    unresolvedObservedGuid.D = static_cast<std::int32_t>(0xF862CC2Bu);
    const bool hasUnattributedObservedGuid = EqualGuid(spawnerGuid, unresolvedObservedGuid);
    if (!isUnresolvedBVent && !hasUnattributedObservedGuid)
    {
        return;
    }

    const SDK::FVector location = actor->RootComponent == nullptr
        ? SDK::FVector{} : actor->RootComponent->K2_GetComponentLocation();
    LOG_INFO("Replay: incidental %s observation actor=%s native-guid=%08X-%08X-%08X-%08X position=(%.1f,%.1f,%.1f); records are not assumed related",
        isUnresolvedBVent ? "authored-B-vent" : "unattributed-GUID",
        actor->GetFullName().c_str(), static_cast<unsigned int>(spawnerGuid.A),
        static_cast<unsigned int>(spawnerGuid.B), static_cast<unsigned int>(spawnerGuid.C),
        static_cast<unsigned int>(spawnerGuid.D), location.X, location.Y, location.Z);
}

/** Reports original native spawner initialization state only for successfully reset GUIDs. */
void ReplayNativeBindings::ObserveResetSpawnerBeginPlay(SDK::AActor* actor,
    const SDK::FGuid& spawnerGuid)
{
    if (!_resetBatchApplied || !WasResetSpawnerGuid(spawnerGuid)
        || !IsActorClass(actor, "MassEnemyAiSpawner"))
    {
        return;
    }

    auto* massSpawner = static_cast<SDK::AMassEnemyAiSpawner*>(actor);
    const SDK::FVector location = actor->RootComponent == nullptr
        ? SDK::FVector{} : actor->RootComponent->K2_GetComponentLocation();
    LOG_INFO("Replay: reset spawner native BeginPlay identity=%s guid=%08X-%08X-%08X-%08X state=%d active=%d spawned=%d location=(%.1f,%.1f,%.1f)",
        actor->GetFullName().c_str(), static_cast<unsigned int>(spawnerGuid.A),
        static_cast<unsigned int>(spawnerGuid.B), static_cast<unsigned int>(spawnerGuid.C),
        static_cast<unsigned int>(spawnerGuid.D), static_cast<int>(massSpawner->SpawnerState),
        massSpawner->ActiveEntitiesCount, massSpawner->SpawnedEntitiesCount,
        location.X, location.Y, location.Z);
}

/** Adds copied GUID words once without retaining the actor or a native container iterator. */
void ReplayNativeBindings::RecordObservedSpawnerGuid(const SDK::FGuid& spawnerGuid)
{
    const std::array<std::uint32_t, 4> words{
        static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
        static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
    if (std::find(_observedSpawnerGuids.begin(), _observedSpawnerGuids.end(), words)
        == _observedSpawnerGuids.end())
    {
        _observedSpawnerGuids.push_back(words);
    }
}

/** Checks a native base class using the supplied actor's reflected hierarchy only. */
bool ReplayNativeBindings::IsActorClass(const SDK::AActor* actor, const char* className)
{
    if (actor == nullptr || actor->Class == nullptr || className == nullptr)
    {
        return false;
    }

    for (SDK::UStruct* currentClass = actor->Class; currentClass != nullptr;
        currentClass = currentClass->SuperStruct)
    {
        if (currentClass->GetName() == className)
        {
            return true;
        }
    }

    return false;
}

/** Tests the actor root's world location against the exact configured 3D bounds. */
bool ReplayNativeBindings::IsInsideFacilityBounds(const SDK::AActor* actor)
{
    if (actor == nullptr || actor->RootComponent == nullptr)
    {
        return false;
    }

    const SDK::FVector location = actor->RootComponent->K2_GetComponentLocation();
    return location.X >= ReplayFacilityBounds::MinimumX
        && location.X < ReplayFacilityBounds::MaximumX
        && location.Y >= ReplayFacilityBounds::MinimumY
        && location.Y < ReplayFacilityBounds::MaximumY
        && location.Z >= ReplayFacilityBounds::MinimumZ
        && location.Z < ReplayFacilityBounds::MaximumZ;
}

/** Reads SpawnerGuid through metadata owned by the supplied live spawner. */
bool ReplayNativeBindings::ReadSpawnerGuid(const SDK::ACrAISpawner* spawner,
    SDK::FGuid* spawnerGuid)
{
    if (spawner == nullptr || spawnerGuid == nullptr || _self == nullptr
        || _self->hooks == nullptr || _self->hooks->ObjectProperties == nullptr)
    {
        return false;
    }

    auto* mutableSpawner = const_cast<SDK::ACrAISpawner*>(spawner);
    IPluginObjectProperties* properties = _self->hooks->ObjectProperties;
    PluginPropertyHandle property = properties->FindPropertyOnObject(mutableSpawner, "SpawnerGuid");
    if (property == nullptr || properties->GetPropertyKind(property) != PluginPropertyKind::Struct
        || properties->GetPropertySize(property) != sizeof(SDK::FGuid))
    {
        return false;
    }

    const void* rawValue = properties->GetPropertyRawPtr(mutableSpawner, property);
    if (rawValue == nullptr)
    {
        return false;
    }

    *spawnerGuid = *static_cast<const SDK::FGuid*>(rawValue);
    const SDK::FGuid invalidGuid{};
    return !EqualGuid(*spawnerGuid, invalidGuid);
}

/** Confirms that the native player type appears in the supplied pawn's class chain. */
bool ReplayNativeBindings::IsForgottenEnginePlayerClass(const SDK::AActor* actor)
{
    return IsActorClass(actor, "CrCharacterPlayerBase");
}

/** Compares a GUID key from the GameState map by its four native words. */
bool ReplayNativeBindings::EqualGuid(const SDK::FGuid& left, const SDK::FGuid& right)
{
    return left.A == right.A && left.B == right.B && left.C == right.C && left.D == right.D;
}

/** Checks whether this GUID has already been reported during the admitted world. */
bool ReplayNativeBindings::HasObservedSpawnerGuid(const SDK::FGuid& spawnerGuid)
{
    const std::array<std::uint32_t, 4> words{
        static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
        static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
    return std::find(_observedSpawnerGuids.begin(), _observedSpawnerGuids.end(), words)
        != _observedSpawnerGuids.end();
}

/** Checks copied native GUID words selected by the batch that actually completed. */
bool ReplayNativeBindings::WasResetSpawnerGuid(const SDK::FGuid& spawnerGuid)
{
    const std::array<std::uint32_t, 4> words{
        static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
        static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
    return std::find(_resetSpawnerGuids.begin(), _resetSpawnerGuids.end(), words)
        != _resetSpawnerGuids.end();
}

/** Cancels pending or admitted state when its exact world ends. */
void ReplayNativeBindings::CancelSaveLoadRearm(SDK::UWorld* world)
{
    if (world == nullptr || world == _pendingRearmWorld)
    {
        _saveLoadRearmPending = false;
        _pendingRearmWorld = nullptr;
        _runtimeEvaluationQueued = false;
    }

    if (world == nullptr || world == _eligibleWorld || world == _resetBatchWorld)
    {
        _eligibleWorld = nullptr;
        _observedSpawnerGuids.clear();
        _resetBatchAttempted = false;
        _resetBatchApplied = false;
        _resetBatchWorld = nullptr;
        _resetSpawnerGuids.clear();
    }
}
