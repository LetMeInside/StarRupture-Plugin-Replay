/**
 * Coordinates facility reset staging, native spawner and timeline mutations, finale proofs,
 * and bounded Client Debug evidence for the existing RedKeycard validation hook.
 * Resident actor inspection follows only the authoritative world's relevant loaded levels.
 */
#include "ReplayNativeBindings.h"
#include "ReplayFacilityBounds.h"
#include "ReplayFinaleSpawnerCatalog.h"
#include "ReplayFoundableRegeneration.h"
#include "ReplayInfectionRegeneration.h"
#include "ReplayDoorRegeneration.h"
#include "ReplayCentralCoreSpawnerRegeneration.h"
#include "ReplayCompletionPresentation.h"
#include "ReplaySpawnerCatalog.h"
#include "ReplayTimelineDeviceRegeneration.h"
#include "Config/Config.h"

#include "plugin_helpers.h"

#include <algorithm>
#include <cstring>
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
#include "LevelSequence_classes.hpp"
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

    using HasRequiredCardFunction =
        bool(__fastcall*)(SDK::ACrMegamachineDoor*);

    HasRequiredCardFunction g_originalHasRequiredCard = nullptr;

    std::int32_t g_liveDoorWasOpenedOffset = -1;
    std::uint32_t g_liveDoorWasOpenedSize = 0;
    PluginFieldCandidate g_liveDoorWasOpenedRows[]{
        { 130045, 0x32A, sizeof(bool), 0, nullptr }
    };

#ifdef _DEBUG
    using GetWorldTimerManagerFunction = void*(__fastcall*)(const SDK::UWorld*);
    using FindTimerFunction = void*(__fastcall*)(void*, const SDK::FTimerHandle&);
    using ClearTimerFunction = void(__fastcall*)(void*, SDK::FTimerHandle);

    GetWorldTimerManagerFunction g_getWorldTimerManager = nullptr;
    FindTimerFunction g_findTimer = nullptr;
    ClearTimerFunction g_clearTimer = nullptr;
#endif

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
HookHandle ReplayNativeBindings::_hasRequiredCardHook = nullptr;
std::uintptr_t ReplayNativeBindings::_hasRequiredCardAddress = 0;
bool ReplayNativeBindings::_nativeBindingsResolved = false;
bool ReplayNativeBindings::_saveLoadRearmPending = false;
bool ReplayNativeBindings::_resetBatchAttempted = false;
bool ReplayNativeBindings::_resetBatchApplied = false;
bool ReplayNativeBindings::_runtimeEvaluationQueued = false;
bool ReplayNativeBindings::_finaleReplayAttempted = false;
bool ReplayNativeBindings::_finaleReplayPrepared = false;
bool ReplayNativeBindings::_finaleActorEvaluationQueued = false;
std::uint8_t ReplayNativeBindings::_finaleChildTimelineMask = 0;
int32_t ReplayNativeBindings::_finaleRadiationBefore = -1;
SDK::UWorld* ReplayNativeBindings::_pendingRearmWorld = nullptr;
SDK::UWorld* ReplayNativeBindings::_eligibleWorld = nullptr;
SDK::UWorld* ReplayNativeBindings::_resetBatchWorld = nullptr;
SDK::UWorld* ReplayNativeBindings::_finaleReplayWorld = nullptr;
SDK::ULevel* ReplayNativeBindings::_finaleReplayLevel = nullptr;
std::uint8_t ReplayNativeBindings::_finaleActorBeginPlayMask = 0;
std::vector<std::array<std::uint32_t, 4>> ReplayNativeBindings::_observedSpawnerGuids{};
std::vector<std::array<std::uint32_t, 4>> ReplayNativeBindings::_resetSpawnerGuids{};
#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
bool ReplayNativeBindings::_debugSuppressionReported = false;
std::array<ReplayNativeBindings::RedKeycardDiagnosticSnapshot, 3>
    ReplayNativeBindings::_lastRedKeycardDiagnostics{};
#endif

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

#ifdef MODLOADER_CLIENT_BUILD
/** Resolves the CL-130045 actor field used to release the FE1 RedKeycard restriction.
 * @param self Replay plugin identity used by the interface 72 field resolver.
 * @param scanner Initialization-time field resolver supplied by ModLoader.
 * @return True only when the native field offset and size match the verified layout.
 */
bool ReplayNativeBindings::ResolveLiveDoorWasOpenedField(IPluginSelf* self,
    IPluginHookScanner* scanner)
{
    g_liveDoorWasOpenedOffset = -1;
    g_liveDoorWasOpenedSize = 0;
    const bool fieldResolved = ResolveNativeField(scanner, self,
        "ACrMegamachineDoor::bWasOpened", "ACrMegamachineDoor", "bWasOpened",
        PLUGIN_FIELD_NATIVE, sizeof(bool), 0x32A, g_liveDoorWasOpenedRows, 1,
        &g_liveDoorWasOpenedOffset, &g_liveDoorWasOpenedSize);
    return fieldResolved && g_liveDoorWasOpenedOffset >= 0
        && g_liveDoorWasOpenedSize == sizeof(bool)
        && static_cast<std::size_t>(g_liveDoorWasOpenedOffset)
            <= sizeof(SDK::ACrMegamachineDoor) - sizeof(bool);
}
#endif

#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
/** Binds the three operations used to cancel an actor's native creation timer. */
bool ReplayNativeBindings::ResolveDebugSpawnerTimerBindings(IPluginSelf* self, IPluginHookScanner* scanner)
{
    g_getWorldTimerManager = reinterpret_cast<GetWorldTimerManagerFunction>(
        ResolveNativeAddress(scanner, self, "UWorld::GetTimerManager",
            "48 8B 81 30 02 00 00 48 85 C0 74 08 48 8B 80 20 01 00 00 C3 48 8B 81 28",
            PLUGIN_SCAN_CODE));
    g_findTimer = reinterpret_cast<FindTimerFunction>(
        ResolveNativeAddress(scanner, self, "FTimerManager::FindTimer",
            "48 89 5C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8B F2 48 8B F9 E8 A6 BD",
            PLUGIN_SCAN_FUNCTION_START));
    g_clearTimer = reinterpret_cast<ClearTimerFunction>(
        ResolveNativeAddress(scanner, self, "FTimerManager::InternalClearTimer",
            "48 89 5C 24 08 48 89 54 24 10 57 48 83 EC 20 48 8B DA 48 8B F9 E8 86 44",
            PLUGIN_SCAN_FUNCTION_START));
    return g_getWorldTimerManager && g_findTimer && g_clearTimer;
}

#endif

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
    _hasRequiredCardAddress = 0;
    g_liveFinishedSpawnerGuidsOffset = -1;
    g_liveFinishedSpawnerGuidsSize = 0;
    g_handlerSpawnersOffset = -1;
    g_handlerSpawnersSize = 0;
    g_massEntityManagerOffset = -1;
    g_massEntityManagerFieldSize = 0;
    g_spawnRequestsOffset = -1;
    g_spawnRequestsSize = 0;
    g_liveDoorWasOpenedOffset = -1;
    g_liveDoorWasOpenedSize = 0;
    if (self == nullptr || scanner == nullptr)
    {
        return false;
    }

    const bool liveDoorFieldResolved = ResolveLiveDoorWasOpenedField(self, scanner);

    g_isPlayerInForgottenEngine = reinterpret_cast<IsPlayerInForgottenEngineFunction>(
        ResolveNativeAddress(scanner, self, "ACrCharacterPlayerBase::IsPlayerInForgottenEngine",
            nullptr, PLUGIN_SCAN_FUNCTION_START));
    _hasRequiredCardAddress = ResolveNativeAddress(scanner, self,
        "ACrMegamachineDoor::HasRequiredCard",
        "48 89 5C 24 10 57 48 83 EC 20 48 8B B9 78 03 00 00 48 8B D9 48 85 FF 74 ?? E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8D 50 30 48 63 40 38 3B 47 38",
        PLUGIN_SCAN_FUNCTION_START);
    const bool massAdmissionBindingsResolved = ResolveMassAdmissionBindings(self, scanner);
    const bool requestBindingsResolved = ResolvePendingRequestBindings(self, scanner);
    const bool spawnerBindingsResolved = ResolveOrdinarySpawnerBindings(self, scanner);
    const bool foundableBindingsResolved = Replay::ReplayFoundableRegeneration::ResolveBindings(self, scanner);
    const bool infectionBindingsResolved = Replay::ReplayInfectionRegeneration::ResolveBindings(self, scanner);
    const bool timelineDeviceBindingsResolved = Replay::ReplayTimelineDeviceRegeneration::ResolveBindings(self, scanner);
    const bool centralCoreSpawnerBindingsResolved =
        Replay::ReplayCentralCoreSpawnerRegeneration::ResolveBindings(self, scanner);
    _nativeBindingsResolved = g_isPlayerInForgottenEngine != nullptr
        && _hasRequiredCardAddress != 0
        && spawnerBindingsResolved && massAdmissionBindingsResolved
        && requestBindingsResolved && foundableBindingsResolved && infectionBindingsResolved
        && timelineDeviceBindingsResolved && centralCoreSpawnerBindingsResolved
        && liveDoorFieldResolved;
#ifdef _DEBUG
    _nativeBindingsResolved = ResolveDebugSpawnerTimerBindings(self, scanner) && _nativeBindingsResolved;
#endif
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

/** Installs a reversible per-door gate without changing serialized door or player state. */
bool ReplayNativeBindings::InstallKeycardProgressionRestriction()
{
#ifdef MODLOADER_CLIENT_BUILD
    if (_self == nullptr || _self->hooks == nullptr || _self->hooks->Hooks == nullptr
        || _self->hooks->Hooks->Install == nullptr || _self->hooks->Hooks->Remove == nullptr
        || _hasRequiredCardAddress == 0)
    {
        return false;
    }

    g_originalHasRequiredCard = nullptr;
    _hasRequiredCardHook = _self->hooks->Hooks->Install(_hasRequiredCardAddress,
        reinterpret_cast<void*>(&ReplayNativeBindings::HasRequiredCardDetour),
        reinterpret_cast<void**>(&g_originalHasRequiredCard));
    if (_hasRequiredCardHook == nullptr || g_originalHasRequiredCard == nullptr)
    {
        if (_hasRequiredCardHook != nullptr && _self->hooks->Hooks->Remove != nullptr)
        {
            _self->hooks->Hooks->Remove(_hasRequiredCardHook);
        }

        _hasRequiredCardHook = nullptr;
        g_originalHasRequiredCard = nullptr;
        LOG_ERROR("Replay: FE1 RedKeycard progression hook installation failed");
        return false;
    }

    LOG_INFO("Replay: FE1 RedKeycard progression restriction installed at native door validation");
    return true;
#else
    return true;
#endif
}

/** Clears transient world eligibility and the one required Client function pointer. */
void ReplayNativeBindings::Shutdown()
{
    CancelSaveLoadRearm(nullptr);
#ifdef MODLOADER_CLIENT_BUILD
    if (_hasRequiredCardHook != nullptr && _self != nullptr && _self->hooks != nullptr
        && _self->hooks->Hooks != nullptr && _self->hooks->Hooks->Remove != nullptr)
    {
        _self->hooks->Hooks->Remove(_hasRequiredCardHook);
    }

    _hasRequiredCardHook = nullptr;
    g_originalHasRequiredCard = nullptr;
#endif
    _self = nullptr;
#ifdef MODLOADER_CLIENT_BUILD
    g_liveDoorWasOpenedOffset = -1;
    g_liveDoorWasOpenedSize = 0;
#ifdef _DEBUG
    g_getWorldTimerManager = nullptr;
    g_findTimer = nullptr;
    g_clearTimer = nullptr;
    _lastRedKeycardDiagnostics = {};
#endif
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

    if (_finaleReplayAttempted && _finaleReplayWorld == currentWorld)
    {
        LOG_INFO("Replay: FE finale replay already attempted for this loaded world");
        return;
    }

    _eligibleWorld = nullptr;
    _observedSpawnerGuids.clear();
    _resetBatchAttempted = false;
    _resetBatchApplied = false;
    _resetBatchWorld = nullptr;
    _resetSpawnerGuids.clear();
    _finaleReplayAttempted = false;
    _finaleReplayPrepared = false;
    _finaleActorEvaluationQueued = false;
    _finaleReplayLevel = nullptr;
    _finaleActorBeginPlayMask = 0;
    _finaleChildTimelineMask = 0;
    _finaleRadiationBefore = -1;
    _finaleReplayWorld = nullptr;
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

    if (!IsCompletedSaveEligible(requestedWorld))
    {
        return;
    }

    bool cancelFinalePreparation = false;
    ResetOrdinarySpawnerBatch(requestedWorld, cancelFinalePreparation);
    if (!cancelFinalePreparation)
    {
        PrepareFinaleReplayForWorld(requestedWorld);
    }
#endif
}

/** Receives a prepared actor request after the native engine tick returns. */
void ReplayNativeBindings::RunPendingFinaleActorInitialization(void* context)
{
#ifdef MODLOADER_CLIENT_BUILD
    SDK::ULevel* level = static_cast<SDK::ULevel*>(context);
    SDK::UWorld* world = _finaleReplayWorld;
    _finaleActorEvaluationQueued = false;
    if (!_finaleReplayPrepared || world == nullptr || level == nullptr
        || level != _finaleReplayLevel || world != CurrentWorld()
        || _self == nullptr || _self->hooks == nullptr
        || _self->hooks->Engine == nullptr || _self->hooks->Engine->IsGameThread == nullptr
        || !_self->hooks->Engine->IsGameThread())
    {
        LOG_WARN("Replay: finale resident rearm deferred; prepared world or post-tick thread changed");
        return;
    }

    if (!IsLevelResidentInWorld(world, level))
    {
        _finaleReplayLevel = nullptr;
        _finaleActorBeginPlayMask = 0;
        LOG_INFO("Replay: finale resident rearm deferred; callback-supplied cell level streamed out before post-tick continuation");
        return;
    }

    ApplyPreparedFinaleToResidentActors(world, level);
#else
    (void)context;
#endif
}

/** Prepares only the existing station record after the full unloaded-case gate passes. */
bool ReplayNativeBindings::PrepareFinaleReplayForWorld(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    _finaleReplayAttempted = true;
    _finaleReplayWorld = world;
    _finaleReplayLevel = nullptr;
    _finaleActorBeginPlayMask = 0;
    if (world == nullptr || world != CurrentWorld())
    {
        LOG_WARN("Replay: finale reset denied; authoritative world is unavailable");
        return false;
    }

    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    int32_t radiation = -1;
    if (!InspectFinaleReplayOwnerState(world, &record, &radiation))
    {
        LOG_WARN("Replay: finale reset denied; standalone authority, Active completion, outside player, or completed station record is unverified");
        return false;
    }

    std::size_t residentActors = 0;
    if (!InspectFinaleCellResidency(world, &residentActors) || residentActors != 0)
    {
        LOG_WARN("Replay: finale reset denied; authored station, child, or finale spawner actors are resident or their levels are unreadable count=%llu",
            static_cast<unsigned long long>(residentActors));
        return false;
    }

    if (!ConfirmNoFinaleSpawnerWork(world))
    {
        LOG_WARN("Replay: finale reset denied; native timeline-owned spawner state is not clean");
        return false;
    }

    return ApplyFinaleReplayPreparation(world, record, radiation);
#else
    (void)world;
    return false;
#endif
}

/** Holds station interaction closed until its resident timeline set is ready. */
bool ReplayNativeBindings::ApplyFinaleReplayPreparation(SDK::UWorld* world,
    SDK::FMegamachineTimelineDeviceSaveData* record, int32_t radiation)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || record == nullptr || radiation < 0)
    {
        return false;
    }

    record->State = SDK::ECrMegamachineDeviceState::Running;
    record->CurrentTime = 0.0f;
    _finaleRadiationBefore = radiation;
    _finaleReplayPrepared = true;
    _finaleChildTimelineMask = 0;
    LOG_INFO("Replay: finale save-load preparation passed; station record held Running at time 0 while the original restore path settles, global Active=yes radiation=%d; awaiting natural station and three child BeginPlay callbacks",
        radiation);
    if (!VerifyPreparedFinaleState(world, radiation, false))
    {
        _finaleReplayPrepared = false;
        LOG_WARN("Replay: finale reset denied after preparation; authoritative state verification failed");
        return false;
    }

    return true;
#else
    (void)world;
    (void)record;
    (void)radiation;
    return false;
#endif
}

/** Validates the known completed station record and untouched global progression. */
bool ReplayNativeBindings::InspectFinaleReplayOwnerState(SDK::UWorld* world,
    SDK::FMegamachineTimelineDeviceSaveData** record, int32_t* radiation)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || record == nullptr || radiation == nullptr)
    {
        return false;
    }

    auto* gameState = static_cast<SDK::ACrGameStateBase*>(world->GameState);
    bool globalActive = false;
    const bool recordKnown = ReadStationRecord(gameState, record);
    const bool completionKnown = IsForgottenEngineActive(gameState, &globalActive);
    const auto occupancy = ReadLocalPlayerOccupancy(world);
    *radiation = gameState != nullptr && gameState->MapMenuDataReplicationHelper != nullptr
        ? gameState->MapMenuDataReplicationHelper->CurrentRadiationLevelReplicated : -1;
    const bool eligible = world->NetDriver == nullptr && gameState != nullptr
        && gameState->Role == SDK::ENetRole::ROLE_Authority && completionKnown && globalActive
        && occupancy == OccupancyResult::Outside && recordKnown && *record != nullptr
        && (*record)->bWasActivated
        && (*record)->State == SDK::ECrMegamachineDeviceState::ReadyToStart
        && (*record)->CurrentTime > 0.0f && *radiation >= 0;
    if (!eligible)
    {
        const char* occupancyName = occupancy == OccupancyResult::Outside ? "outside"
            : occupancy == OccupancyResult::Inside ? "inside" : "unknown";
        LOG_WARN("Replay: finale owner preflight standalone=%s authority=%s Active=%s occupancy=%s station-record=%s activated=%s state=%d time=%.3f radiation=%d",
            world->NetDriver == nullptr ? "yes" : "no",
            gameState != nullptr && gameState->Role == SDK::ENetRole::ROLE_Authority ? "yes" : "no",
            completionKnown && globalActive ? "yes" : "no", occupancyName,
            recordKnown ? "present" : "missing",
            *record != nullptr && (*record)->bWasActivated ? "yes" : "no",
            *record != nullptr ? static_cast<int32_t>((*record)->State) : -1,
            *record != nullptr ? (*record)->CurrentTime : -1.0f, *radiation);
    }

    return eligible;
#else
    (void)world;
    (void)record;
    (void)radiation;
    return false;
#endif
}

/** Requires the verified finale GUIDs to have no saved finish, live entity, or request. */
bool ReplayNativeBindings::ConfirmNoFinaleSpawnerWork(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || g_getMassEnemySpawnSubsystem == nullptr)
    {
        LOG_WARN("Replay: finale native preflight unavailable; authoritative spawn subsystem binding or world is missing");
        return false;
    }

    std::vector<std::array<std::uint32_t, 4>> finaleGuids(
        ReplayFinaleSpawnerCatalog::GuidWords().begin(), ReplayFinaleSpawnerCatalog::GuidWords().end());
    SDK::UMassEnemySpawnSubsystem* spawnSubsystem = g_getMassEnemySpawnSubsystem(world);
    void* finishedGuids = nullptr;
    if (spawnSubsystem == nullptr || !ReadFinishedSpawnerGuids(spawnSubsystem, &finishedGuids))
    {
        LOG_WARN("Replay: finale native preflight unavailable; live finished-spawner set could not be read");
        return false;
    }

    const std::size_t finishedMatches = CountGuidSnapshot(finishedGuids, finaleGuids);
    std::size_t validEntities = 0;
    std::size_t invalidHandles = 0;
    if (!InspectRegisteredSpawnerEntities(world, finaleGuids, &validEntities, &invalidHandles))
    {
        LOG_WARN("Replay: finale native preflight unavailable; handler map or Mass entity manager could not be inspected");
        return false;
    }

    std::size_t pendingRequests = 0;
    if (!InspectPendingSpawnRequests(world, finaleGuids, &pendingRequests))
    {
        LOG_WARN("Replay: finale native preflight unavailable; pending spawn request collection could not be inspected");
        return false;
    }

    LOG_INFO("Replay: timeline-owned finale admission GUIDs=%llu finished=%llu Mass-registrations-valid/invalid=%llu/%llu pending-requests=%llu",
        static_cast<unsigned long long>(finaleGuids.size()),
        static_cast<unsigned long long>(finishedMatches),
        static_cast<unsigned long long>(validEntities),
        static_cast<unsigned long long>(invalidHandles),
        static_cast<unsigned long long>(pendingRequests));
    return finishedMatches == 0 && validEntities == 0 && invalidHandles == 0
        && pendingRequests == 0;
#else
    (void)world;
    return false;
#endif
}

/** Counts resident finale actors from the direct, SDK-validated ULevel::Actors array. */
bool ReplayNativeBindings::InspectFinaleCellResidency(SDK::UWorld* world,
    std::size_t* residentFinaleActors)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || residentFinaleActors == nullptr)
    {
        return false;
    }

    *residentFinaleActors = 0;
    for (SDK::ULevel* level : world->Levels)
    {
        std::string packageName;
        if (!GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        if (!ReplayFinaleSpawnerCatalog::IsRelevantCell(packageName.c_str()))
        {
            continue;
        }

        if (!CountResidentFinaleActors(&level->Actors, residentFinaleActors))
        {
            return false;
        }
    }

    return true;
#else
    (void)world;
    (void)residentFinaleActors;
    return false;
#endif
}

/** Reads the outermost package identity through the supplied level's direct outer chain. */
bool ReplayNativeBindings::GetLevelCellPackageName(SDK::ULevel* level,
    std::string* packageName)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (level == nullptr || packageName == nullptr)
    {
        return false;
    }

    SDK::UObject* outermost = level;
    while (outermost->Outer != nullptr)
    {
        outermost = outermost->Outer;
    }

    *packageName = outermost->Name.ToString();
    return !packageName->empty();
#else
    (void)level;
    (void)packageName;
    return false;
#endif
}

/** Validates a borrowed level pointer by membership before dereferencing it. */
bool ReplayNativeBindings::IsLevelResidentInWorld(SDK::UWorld* world,
    SDK::ULevel* level)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || level == nullptr)
    {
        return false;
    }

    for (SDK::ULevel* loadedLevel : world->Levels)
    {
        if (loadedLevel == level)
        {
            return level->OwningWorld == world;
        }
    }

    return false;
#else
    (void)world;
    (void)level;
    return false;
#endif
}

/** Counts only the exact station, three child sequences, and 42 finale spawner GUIDs. */
bool ReplayNativeBindings::CountResidentFinaleActors(const UC::TArray<SDK::AActor*>* actors,
    std::size_t* residentFinaleActors)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actors == nullptr || residentFinaleActors == nullptr)
    {
        return false;
    }

    for (int32_t index = 0; index < actors->Num(); ++index)
    {
        SDK::AActor* actor = actors->operator[](index);
        if (actor == nullptr || actor->Class == nullptr)
        {
            continue;
        }

        const std::string className = actor->Class->GetName();
        if (className == "BP_EngineControlStation_Sequencer_C")
        {
            ++*residentFinaleActors;
        }
        else if (GetFinaleChildTimelineIndex(actor) >= 0)
        {
            ++*residentFinaleActors;
        }
        else if (IsActorClass(actor, "CrAISpawner"))
        {
            SDK::FGuid guid{};
            if (!ReadSpawnerGuid(static_cast<SDK::ACrAISpawner*>(actor), &guid))
            {
                return false;
            }

            if (IsFinaleSpawnerGuid(guid))
            {
                ++*residentFinaleActors;
            }
        }
    }

    return true;
#else
    (void)actors;
    (void)residentFinaleActors;
    return false;
#endif
}

/** Compares a native GUID to the verified finale-only admission manifest. */
bool ReplayNativeBindings::IsFinaleSpawnerGuid(const SDK::FGuid& spawnerGuid)
{
#ifdef MODLOADER_CLIENT_BUILD
    const std::array<std::uint32_t, 4> words{
        static_cast<std::uint32_t>(spawnerGuid.A), static_cast<std::uint32_t>(spawnerGuid.B),
        static_cast<std::uint32_t>(spawnerGuid.C), static_cast<std::uint32_t>(spawnerGuid.D)};
    const auto& finaleGuids = ReplayFinaleSpawnerCatalog::GuidWords();
    return std::find(finaleGuids.begin(), finaleGuids.end(), words) != finaleGuids.end();
#else
    (void)spawnerGuid;
    return false;
#endif
}

/** Collects one exact station and one placed child actor for each authored wave. */
bool ReplayNativeBindings::CollectResidentFinaleActors(SDK::UWorld* world,
    SDK::ULevel* level,
    SDK::ACrMegamachineMainEngine** station,
    std::array<SDK::ACrTimelineEvent*, 3>* childTimelines)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || level == nullptr || station == nullptr || childTimelines == nullptr)
    {
        return false;
    }

    *station = nullptr;
    childTimelines->fill(nullptr);
    if (!IsLevelResidentInWorld(world, level))
    {
        return false;
    }

    std::string packageName;
    if (!GetLevelCellPackageName(level, &packageName)
        || packageName != "3805HNIVPJ4QZD0DISUJO4TOI"
        || !InspectOneFinaleCellLevel(level, station, childTimelines))
    {
        return false;
    }

    if (*station == nullptr
        || std::find(childTimelines->begin(), childTimelines->end(), nullptr) != childTimelines->end())
    {
        LOG_INFO("Replay: finale resident set incomplete; station=%s waves=%s%s%s",
            *station != nullptr ? "present" : "missing",
            (*childTimelines)[0] != nullptr ? "1" : "-",
            (*childTimelines)[1] != nullptr ? "2" : "-",
            (*childTimelines)[2] != nullptr ? "3" : "-");
        return false;
    }

    return true;
#else
    (void)world;
    (void)level;
    (void)station;
    (void)childTimelines;
    return false;
#endif
}

/** Reads the direct SDK actor array from the supplied, already-resident finale level. */
bool ReplayNativeBindings::InspectOneFinaleCellLevel(SDK::ULevel* level,
    SDK::ACrMegamachineMainEngine** station,
    std::array<SDK::ACrTimelineEvent*, 3>* childTimelines)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (level == nullptr)
    {
        return false;
    }

    return CollectOneFinaleCellActors(&level->Actors, station, childTimelines);
#else
    (void)level;
    (void)station;
    (void)childTimelines;
    return false;
#endif
}

/** Adds exact resident station and child actors while rejecting duplicates. */
bool ReplayNativeBindings::CollectOneFinaleCellActors(const UC::TArray<SDK::AActor*>* actors,
    SDK::ACrMegamachineMainEngine** station,
    std::array<SDK::ACrTimelineEvent*, 3>* childTimelines)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actors == nullptr || station == nullptr || childTimelines == nullptr)
    {
        return false;
    }

    for (int32_t index = 0; index < actors->Num(); ++index)
    {
        SDK::AActor* actor = actors->operator[](index);
        if (!CollectFinaleActor(actor, station, childTimelines))
        {
            return false;
        }
    }

    return true;
#else
    (void)actors;
    (void)station;
    (void)childTimelines;
    return false;
#endif
}

/** Adds one station or wave actor after checking its exact authored identity. */
bool ReplayNativeBindings::CollectFinaleActor(SDK::AActor* actor,
    SDK::ACrMegamachineMainEngine** station,
    std::array<SDK::ACrTimelineEvent*, 3>* childTimelines)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actor == nullptr || actor->Class == nullptr || station == nullptr
        || childTimelines == nullptr)
    {
        return true;
    }

    const std::string className = actor->Class->GetName();
    if (className == "BP_EngineControlStation_Sequencer_C")
    {
        if (*station != nullptr || !IsExactFinaleStation(actor))
        {
            LOG_WARN("Replay: finale resident scan found a duplicate station or station GUID mismatch");
            return false;
        }

        *station = static_cast<SDK::ACrMegamachineMainEngine*>(actor);
        return true;
    }

    const int32_t childIndex = GetFinaleChildTimelineIndex(actor);
    if (childIndex < 0)
    {
        return true;
    }

    if ((*childTimelines)[childIndex] != nullptr)
    {
        LOG_WARN("Replay: finale resident scan found duplicate authored child timeline index=%d", childIndex + 1);
        return false;
    }

    (*childTimelines)[childIndex] = static_cast<SDK::ACrTimelineEvent*>(actor);
    return true;
#else
    (void)actor;
    (void)station;
    (void)childTimelines;
    return false;
#endif
}

/** Resolves the exact placed wave index from its existing sequence actor relationship. */
int32_t ReplayNativeBindings::GetFinaleChildTimelineIndex(const SDK::AActor* actor)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actor == nullptr || actor->Class == nullptr)
    {
        return -1;
    }

    const std::string className = actor->Class->GetName();
    if (className.find("BP_MainEngine_Event_WavE_") != 0)
    {
        return -1;
    }

    const auto* sequenceActor = static_cast<const SDK::ALevelSequenceActor*>(actor);
    if (sequenceActor->LevelSequenceAsset == nullptr)
    {
        return -1;
    }

    const std::string assetName = sequenceActor->LevelSequenceAsset->GetName();
    if (assetName == "LS_FE_MainEngineActivation_Wave_1")
    {
        return 0;
    }

    if (assetName == "LS_FE_MainEngineActivation_Wave_2")
    {
        return 1;
    }

    if (assetName == "LS_FE_MainEngineActivation_Wave_3")
    {
        return 2;
    }

    return -1;
#else
    (void)actor;
    return -1;
#endif
}

/** Verifies that a supplied station is the known authored instance, not a class peer. */
bool ReplayNativeBindings::IsExactFinaleStation(const SDK::AActor* actor)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actor == nullptr || actor->Class == nullptr
        || actor->Class->GetName() != "BP_EngineControlStation_Sequencer_C")
    {
        return false;
    }

    const auto* station = static_cast<const SDK::ACrMegamachineMainEngine*>(actor);
    return static_cast<std::uint32_t>(station->Guid.A) == 0xF1406BABu
        && static_cast<std::uint32_t>(station->Guid.B) == 0x4354DEA6u
        && static_cast<std::uint32_t>(station->Guid.C) == 0x91B4FA9Fu
        && static_cast<std::uint32_t>(station->Guid.D) == 0xE5D0CD88u;
#else
    (void)actor;
    return false;
#endif
}

/** Validates the complete resident actor set before rewinding any sequence. */
bool ReplayNativeBindings::ValidateResidentFinaleActors(
    SDK::ACrMegamachineMainEngine* station,
    const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (station == nullptr || !IsExactFinaleStation(station))
    {
        LOG_WARN("Replay: finale resident preflight denied; exact placed station identity is unavailable");
        return false;
    }

    if (!station->bWasActivated || station->ItemNeededToUnlock.Get() == nullptr
        || station->State != SDK::ECrMegamachineDeviceState::Running || station->bIsLoading
        || station->CurrentState != SDK::ECrTimelineState::Stopped
        || station->RegisteredSpawners.Num() != 0 || station->ActiveSpawners.Num() != 0)
    {
        LOG_WARN("Replay: finale station preflight activated=%s prerequisite=%s native-state=%d loading=%s timeline-state=%d registered/active=%d/%d",
            station->bWasActivated ? "yes" : "no",
            station->ItemNeededToUnlock.Get() != nullptr ? "present" : "missing",
            static_cast<int32_t>(station->State), station->bIsLoading ? "yes" : "no",
            static_cast<int32_t>(station->CurrentState), station->RegisteredSpawners.Num(),
            station->ActiveSpawners.Num());
        return false;
    }

    for (std::size_t index = 0; index < childTimelines.size(); ++index)
    {
        SDK::ACrTimelineEvent* timeline = childTimelines[index];
        if (timeline != nullptr && timeline->CurrentState == SDK::ECrTimelineState::Stopped
            && timeline->RegisteredSpawners.Num() == 0 && timeline->ActiveSpawners.Num() == 0)
        {
            continue;
        }

        LOG_WARN("Replay: finale child preflight index=%llu timeline-state=%d registered/active=%d/%d",
            static_cast<unsigned long long>(index + 1),
            timeline != nullptr ? static_cast<int32_t>(timeline->CurrentState) : -1,
            timeline != nullptr ? timeline->RegisteredSpawners.Num() : -1,
            timeline != nullptr ? timeline->ActiveSpawners.Num() : -1);
        return false;
    }

    return true;
#else
    (void)station;
    (void)childTimelines;
    return false;
#endif
}

/** Resets each original wave timeline and records one successful initialization per wave. */
bool ReplayNativeBindings::RearmResidentFinaleChildren(
    const std::array<SDK::ACrTimelineEvent*, 3>& childTimelines)
{
#ifdef MODLOADER_CLIENT_BUILD
    for (std::size_t index = 0; index < childTimelines.size(); ++index)
    {
        const std::uint8_t childBit = static_cast<std::uint8_t>(1u << index);
        if ((_finaleChildTimelineMask & childBit) != 0)
        {
            continue;
        }

        if (!ResetFinaleTimeline(childTimelines[index]))
        {
            LOG_WARN("Replay: finale reset denied; authored child timeline failed its Stopped/zero-playhead validation");
            return false;
        }

        _finaleChildTimelineMask = static_cast<std::uint8_t>(_finaleChildTimelineMask | childBit);
        LOG_INFO("Replay: original finale child timeline %llu reset and checkpointed at zero through native timeline operations",
            static_cast<unsigned long long>(index + 1));
    }

    return _finaleChildTimelineMask == 0x07;
#else
    (void)childTimelines;
    return false;
#endif
}

/** Rewinds one stopped original sequence and verifies its native playback position. */
bool ReplayNativeBindings::ResetFinaleTimeline(SDK::ACrTimelineEvent* timeline)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (timeline == nullptr || timeline->CurrentState != SDK::ECrTimelineState::Stopped
        || timeline->RegisteredSpawners.Num() != 0 || timeline->ActiveSpawners.Num() != 0)
    {
        return false;
    }

    timeline->ResetTimeline();
    timeline->CheckpointReached();
    return timeline->CurrentState == SDK::ECrTimelineState::Stopped
        && timeline->GetProgress() == 0.0f;
#else
    (void)timeline;
    return false;
#endif
}

/** Applies the prepared rearm once the exact station and all three waves are resident. */
bool ReplayNativeBindings::ApplyPreparedFinaleToResidentActors(SDK::UWorld* world,
    SDK::ULevel* level)
{
#ifdef MODLOADER_CLIENT_BUILD
    SDK::ACrMegamachineMainEngine* station = nullptr;
    std::array<SDK::ACrTimelineEvent*, 3> children{};
    if (!CollectResidentFinaleActors(world, level, &station, &children))
    {
        LOG_INFO("Replay: finale resident initialization waiting for the exact station and all three original wave actors");
        return false;
    }

    if (!VerifyPreparedFinaleState(world, _finaleRadiationBefore, false))
    {
        LOG_WARN("Replay: finale resident rearm denied; prepared station record or global progression changed before actor initialization");
        _finaleReplayPrepared = false;
        return false;
    }

    if (!ValidateResidentFinaleActors(station, children))
    {
        LOG_WARN("Replay: finale resident rearm denied; station prerequisite, loading, timeline state, or owned spawner arrays are inconsistent");
        _finaleReplayPrepared = false;
        return false;
    }

    if (!RearmResidentFinaleChildren(children))
    {
        return false;
    }

    if (!RearmResidentFinaleStation(world, station))
    {
        _finaleReplayPrepared = false;
        return false;
    }

    _finaleReplayPrepared = false;
    _finaleReplayLevel = nullptr;
    ReplayCompletionPresentation::ArmReplayCompletion(world);
    LOG_INFO("Replay: local Control Station core requirement restored and original finale timelines reset; ready for native core acceptance before ACTIVATE");
    return true;
#else
    (void)world;
    (void)level;
    return false;
#endif
}

/** Rewinds the parent and restores the local station's authored core requirement. */
bool ReplayNativeBindings::RearmResidentFinaleStation(SDK::UWorld* world,
    SDK::ACrMegamachineMainEngine* station)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || station == nullptr || _finaleChildTimelineMask != 0x07
        || !ResetFinaleTimeline(station) || !SetFinaleStationMissingParts(station))
    {
        return false;
    }

    station->SaveMachineState();
    if (!VerifyPreparedFinaleState(world, _finaleRadiationBefore, true))
    {
        LOG_WARN("Replay: finale reset denied after resident rearm; station record or global progression verification failed");
        return false;
    }

    return true;
#else
    (void)world;
    (void)station;
    return false;
#endif
}

/** Calls the exact placed Blueprint setter through its supplied class metadata. */
bool ReplayNativeBindings::SetFinaleStationMissingParts(
    SDK::ACrMegamachineMainEngine* station)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (station == nullptr || !IsExactFinaleStation(station) || station->Class == nullptr)
    {
        return false;
    }

    SDK::UFunction* stateSetter = station->Class->GetFunction(
        "BP_EngineControlStation_Sequencer_C", "SetState");
    if (stateSetter == nullptr)
    {
        LOG_WARN("Replay: finale reset denied; exact station Blueprint SetState function is unavailable on its class");
        return false;
    }

    std::uint64_t stateParameter = static_cast<std::uint8_t>(
        SDK::ECrMegamachineDeviceState::MissingParts);
    station->ProcessEvent(stateSetter, &stateParameter);
    station->bWasActivated = false;
    return station->State == SDK::ECrMegamachineDeviceState::MissingParts
        && !station->bWasActivated;
#else
    (void)station;
    return false;
#endif
}

/** Confirms local station phase and unchanged Active/radiation after each preparation stage. */
bool ReplayNativeBindings::VerifyPreparedFinaleState(SDK::UWorld* world,
    int32_t radiationBefore, bool localCoreRequirementRestored)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>(world->GameState);
    SDK::FMegamachineTimelineDeviceSaveData* record = nullptr;
    bool globalActive = false;
    const bool completionKnown = IsForgottenEngineActive(gameState, &globalActive);
    const bool recordKnown = ReadStationRecord(gameState, &record);
    const int32_t radiationAfter = gameState != nullptr
        && gameState->MapMenuDataReplicationHelper != nullptr
        ? gameState->MapMenuDataReplicationHelper->CurrentRadiationLevelReplicated : -1;
    const SDK::ECrMegamachineDeviceState expectedState = localCoreRequirementRestored
        ? SDK::ECrMegamachineDeviceState::MissingParts
        : _finaleChildTimelineMask == 0x07
            ? SDK::ECrMegamachineDeviceState::ReadyToStart
            : SDK::ECrMegamachineDeviceState::Running;
    const bool stationActivationValid = record != nullptr
        && record->bWasActivated != localCoreRequirementRestored;
    const bool stationRecordValid = recordKnown && record != nullptr && stationActivationValid
        && record->State == expectedState && record->CurrentTime == 0.0f;
    LOG_INFO("Replay: finale state verification station=%s local-core-required=%s record-state=%d time=%.3f FE-active=%s radiation-before/after=%d/%d",
        stationRecordValid ? "valid" : "invalid",
        localCoreRequirementRestored ? "yes" : "no",
        record != nullptr ? static_cast<int32_t>(record->State) : -1,
        record != nullptr ? record->CurrentTime : -1.0f,
        completionKnown && globalActive ? "Active" : "changed/unknown",
        radiationBefore, radiationAfter);
    return completionKnown && globalActive && stationRecordValid
        && radiationBefore >= 0 && radiationAfter == radiationBefore;
#else
    (void)world;
    (void)radiationBefore;
    (void)localCoreRequirementRestored;
    return false;
#endif
}

/** Runs the admitted unloaded FE1 enemy and foundable reset for one authoritative world. */
bool ReplayNativeBindings::ResetOrdinarySpawnerBatch(SDK::UWorld* world, bool& cancelFinalePreparation)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (!AdmitOrdinarySpawnerBatch(world))
    {
        return false;
    }

    bool disableCommonAliens = false;
#ifdef _DEBUG
    disableCommonAliens = ReplayConfig::ReadDisableCommonAliens(_self);
    LOG_INFO("Replay: Debug DisableCommonAliens at ordinary reset = %s",
        disableCommonAliens ? "on" : "off");
#endif

    bool disableDoorResets = false;
#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
    disableDoorResets = ReplayConfig::ReadDisableDoorResets(_self);
#endif
    LOG_INFO("Replay: FE1 facility reset effective DisableDoorResets=%s",
        disableDoorResets ? "on" : "off");

    SDK::UMassEnemySpawnSubsystem* subsystem = nullptr;
    void* finishedSpawnerGuids = nullptr;
    std::size_t matchingBefore = 0;
    std::vector<std::array<std::uint32_t, 4>> selectedGuids;
    std::vector<std::array<std::uint32_t, 4>> preservedBefore;
    if (!PrepareOrdinarySpawnerBatch(world, &subsystem, &finishedSpawnerGuids,
        &matchingBefore, &selectedGuids, &preservedBefore, disableCommonAliens))
    {
        return false;
    }

    if (!PreflightOrdinarySpawnerBatch(world, matchingBefore, selectedGuids))
    {
        return false;
    }

    _resetBatchApplied = ApplyAdmittedReset(world, subsystem, finishedSpawnerGuids,
        selectedGuids, preservedBefore, disableDoorResets, cancelFinalePreparation);
    return _resetBatchApplied;
#else
    (void)world;
    (void)cancelFinalePreparation;
    return false;
#endif
}

/** Captures the authoritative subsystem and all target/preservation values for this batch. */
bool ReplayNativeBindings::PrepareOrdinarySpawnerBatch(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem** subsystem, void** finishedSpawnerGuids,
    std::size_t* matchingBefore,
    std::vector<std::array<std::uint32_t, 4>>* selectedGuids,
    std::vector<std::array<std::uint32_t, 4>>* preservedGuids,
    bool disableCommonAliens)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (subsystem == nullptr || finishedSpawnerGuids == nullptr || matchingBefore == nullptr
        || selectedGuids == nullptr || preservedGuids == nullptr
        || g_getMassEnemySpawnSubsystem == nullptr)
    {
        LOG_WARN("Replay: reset preflight denied; authoritative subsystem binding unavailable");
        return false;
    }

    *subsystem = g_getMassEnemySpawnSubsystem(world);
    if (*subsystem == nullptr || !ReadFinishedSpawnerGuids(*subsystem, finishedSpawnerGuids)
        || !CaptureFinishedGuidBatch(*finishedSpawnerGuids, matchingBefore,
            selectedGuids, preservedGuids, disableCommonAliens))
    {
        LOG_WARN("Replay: reset preflight denied; authoritative live finished set layout or snapshot unavailable");
        return false;
    }

    LOG_INFO("Replay: ordinary catalog entries considered=%llu; selected live finished records before=%llu",
        static_cast<unsigned long long>(ReplaySpawnerCatalog::OrdinaryNonFinaleCount),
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

/** Captures selected catalog targets and every finished identity the batch must preserve. */
bool ReplayNativeBindings::CaptureFinishedGuidBatch(const void* finishedSpawnerGuids,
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
        if (ShouldResetFinishedSpawnerGuid(words[0], words[1], words[2], words[3],
            disableCommonAliens))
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
    const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
    bool disableDoorResets, bool& cancelFinalePreparation)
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

    return PrepareAndApplyRegenerationBatches(world, subsystem, finishedSpawnerGuids,
        selectedGuids, preservedGuids, globalActive, radiation, disableDoorResets,
        cancelFinalePreparation);
#else
    (void)world;
    (void)subsystem;
    (void)finishedSpawnerGuids;
    (void)selectedGuids;
    (void)preservedGuids;
    (void)disableDoorResets;
    (void)cancelFinalePreparation;
    return false;
#endif
}

/** Stages facility-local devices, doors, infections, and foundables before commit. */
bool ReplayNativeBindings::PrepareAndApplyRegenerationBatches(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
    bool globalActive, int32_t radiation, bool disableDoorResets,
    bool& cancelFinalePreparation)
{
#ifdef MODLOADER_CLIENT_BUILD
    void* entityManager = nullptr;
    ReadWorldMassEntityManager(world, &entityManager);
    Replay::ReplayTimelineDeviceRegeneration timelineDevice(_self);
    Replay::ReplayDoorRegeneration doors(_self);
    Replay::ReplayInfectionRegeneration infections;
    Replay::ReplayFoundableRegeneration foundables(_self);
    Replay::ReplayCentralCoreSpawnerRegeneration centralCoreSpawner(_self);
    if (!centralCoreSpawner.Prepare(world))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: FE1 reset denied before live mutation; Central Core spawner admission failed");
        return false;
    }

    if (!PrepareRegenerationBatches(world, entityManager, selectedGuids.size(),
        timelineDevice, doors, infections, foundables, disableDoorResets,
        cancelFinalePreparation))
    {
        return false;
    }

    bool generatorRecordRemoved = false;
    if (!CommitGeneratorAndOrdinaryReset(world, subsystem, finishedSpawnerGuids,
        selectedGuids, preservedGuids, globalActive, radiation, timelineDevice,
        doors, infections, disableDoorResets, &generatorRecordRemoved,
        cancelFinalePreparation))
    {
        return false;
    }

    if (!CommitInfectionAndFoundableBatches(infections, foundables,
        generatorRecordRemoved, selectedGuids.size(), cancelFinalePreparation))
    {
        return false;
    }

    if (!centralCoreSpawner.Commit(world))
    {
        cancelFinalePreparation = true;
        LOG_ERROR("Replay: FE1 reset failed during Central Core spawner rearm; finale preparation cancelled");
        return false;
    }

    return true;
#else
    (void)world;
    (void)subsystem;
    (void)finishedSpawnerGuids;
    (void)selectedGuids;
    (void)preservedGuids;
    (void)globalActive;
    (void)radiation;
    (void)disableDoorResets;
    (void)cancelFinalePreparation;
    return false;
#endif
}

/** Commits prepared infection state before its linked foundable inventories. */
bool ReplayNativeBindings::CommitInfectionAndFoundableBatches(
    Replay::ReplayInfectionRegeneration& infections,
    Replay::ReplayFoundableRegeneration& foundables,
    bool generatorRecordRemoved, std::size_t selectedEnemyTargets,
    bool& cancelFinalePreparation)
{
#ifdef MODLOADER_CLIENT_BUILD
    const Replay::ReplayInfectionRegeneration::CommitResult infectionResult = infections.Commit();
    if (!infectionResult.Succeeded)
    {
        cancelFinalePreparation = true;
        LOG_ERROR("Replay: infection commit failed; facility reset=failed; generator-record-removed=%s ordinary-targets=%llu cyst-records-restored=%llu area-volume-records-restored=%llu infection-native-writes=%llu foundable-commit=no finale-preparation=cancelled",
            generatorRecordRemoved ? "yes" : "no",
            static_cast<unsigned long long>(selectedEnemyTargets),
            static_cast<unsigned long long>(infectionResult.RestoredRecords),
            static_cast<unsigned long long>(infectionResult.RestoredAreaVolumeRecords),
            static_cast<unsigned long long>(infectionResult.NativeWrites));
        return false;
    }

    foundables.Commit();
    return true;
#else
    (void)infections;
    (void)foundables;
    (void)generatorRecordRemoved;
    (void)selectedEnemyTargets;
    (void)cancelFinalePreparation;
    return false;
#endif
}

/** Commits the staged generator record and ordinary reset after final validation. */
bool ReplayNativeBindings::CommitGeneratorAndOrdinaryReset(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
    bool globalActive, int32_t radiation,
    Replay::ReplayTimelineDeviceRegeneration& timelineDevice,
    Replay::ReplayDoorRegeneration& doors,
    Replay::ReplayInfectionRegeneration& infections, bool disableDoorResets,
    bool* generatorRecordRemoved,
    bool& cancelFinalePreparation)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (!ValidateGeneratorResetCommitContext(world, subsystem, finishedSpawnerGuids,
        cancelFinalePreparation))
    {
        return false;
    }

    if (!CommitDoorAndTimelineDeviceReset(world, timelineDevice, doors, infections,
        disableDoorResets, generatorRecordRemoved, cancelFinalePreparation))
    {
        return false;
    }

    if (ApplyFinishedSpawnerReset(world, subsystem, finishedSpawnerGuids,
        selectedGuids, preservedGuids, globalActive, radiation))
    {
        return true;
    }

    ReportOrdinaryResetFailure(*generatorRecordRemoved, cancelFinalePreparation);
    return false;
#else
    (void)world;
    (void)subsystem;
    (void)finishedSpawnerGuids;
    (void)selectedGuids;
    (void)preservedGuids;
    (void)globalActive;
    (void)radiation;
    (void)timelineDevice;
    (void)doors;
    (void)infections;
    (void)disableDoorResets;
    (void)generatorRecordRemoved;
    (void)cancelFinalePreparation;
    return false;
#endif
}

/** Cancels finale preparation and reports an ordinary reset failure after device commit. */
void ReplayNativeBindings::ReportOrdinaryResetFailure(bool generatorRecordRemoved,
    bool& cancelFinalePreparation)
{
    cancelFinalePreparation = true;
    LOG_ERROR("Replay: ordinary reset failed after door/generator record reset; generator-record-removed=%s foundable=not-committed infection=not-committed finale-preparation=cancelled",
        generatorRecordRemoved ? "yes" : "no");
}

/** Validates the live world and native subsystem required by the commit stage. */
bool ReplayNativeBindings::ValidateGeneratorResetCommitContext(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    bool& cancelFinalePreparation)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world != nullptr && world == CurrentWorld() && subsystem != nullptr
        && finishedSpawnerGuids != nullptr && g_unregisterExecutedSpawnerGuid != nullptr)
    {
        return true;
    }

    cancelFinalePreparation = true;
    LOG_WARN("Replay: FE1 reset denied before generator commit; ordinary native reset preflight is unavailable");
    return false;
#else
    (void)world;
    (void)subsystem;
    (void)finishedSpawnerGuids;
    (void)cancelFinalePreparation;
    return false;
#endif
}

/** Commits verified door and timeline records after validating the staged reset state. */
bool ReplayNativeBindings::CommitDoorAndTimelineDeviceReset(SDK::UWorld* world,
    Replay::ReplayTimelineDeviceRegeneration& timelineDevice,
    Replay::ReplayDoorRegeneration& doors,
    Replay::ReplayInfectionRegeneration& infections, bool disableDoorResets,
    bool* generatorRecordRemoved,
    bool& cancelFinalePreparation)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (generatorRecordRemoved == nullptr
        || !ValidatePreparedRegenerationBatches(world, timelineDevice, doors,
            infections, disableDoorResets))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: FE1 reset denied before live mutation; generator, infection, or world state changed after preparation");
        return false;
    }

    if (!disableDoorResets && !CommitDoorRegenerationBatch(doors, cancelFinalePreparation))
    {
        return false;
    }

    const Replay::ReplayTimelineDeviceRegeneration::CommitResult timelineResult = timelineDevice.Commit();
    *generatorRecordRemoved = timelineResult.RecordRemoved;
    LogTimelineDeviceCommitResult(timelineResult);
    if (!timelineResult.Succeeded)
    {
        cancelFinalePreparation = true;
        LOG_ERROR("Replay: generator commit failed after door batch; door-reset=%s ordinary, infection, foundable, and finale commits stopped; removal-attempted=%s removed-verified=%s post-state-verified=%s entries-before/after=%llu/%llu",
            disableDoorResets ? "skipped" : "committed",
            timelineResult.RemovalAttempted ? "yes" : "no",
            timelineResult.RecordRemoved ? "yes" : "no",
            timelineResult.PostStateVerified ? "yes" : "no",
            static_cast<unsigned long long>(timelineResult.EntriesBefore),
            static_cast<unsigned long long>(timelineResult.EntriesAfter));
        return false;
    }

    return true;
#else
    (void)world;
    (void)timelineDevice;
    (void)doors;
    (void)infections;
    (void)disableDoorResets;
    (void)generatorRecordRemoved;
    (void)cancelFinalePreparation;
    return false;
#endif
}

/** Revalidates every staged map and the authoritative world before mutation. */
bool ReplayNativeBindings::ValidatePreparedRegenerationBatches(SDK::UWorld* world,
    Replay::ReplayTimelineDeviceRegeneration& timelineDevice,
    Replay::ReplayDoorRegeneration& doors,
    Replay::ReplayInfectionRegeneration& infections, bool disableDoorResets)
{
#ifdef MODLOADER_CLIENT_BUILD
    return world == CurrentWorld() && timelineDevice.ValidatePreparedState()
        && (disableDoorResets || doors.ValidatePreparedState())
        && infections.ValidatePreparedState();
#else
    (void)world;
    (void)timelineDevice;
    (void)doors;
    (void)infections;
    (void)disableDoorResets;
    return false;
#endif
}

/** Removes verified FE1 door records and confirms all unrelated saved entries remain intact. */
bool ReplayNativeBindings::CommitDoorRegenerationBatch(
    Replay::ReplayDoorRegeneration& doors, bool& cancelFinalePreparation)
{
#ifdef MODLOADER_CLIENT_BUILD
    const Replay::ReplayDoorRegeneration::CommitResult result = doors.Commit();
    LOG_INFO("Replay: FE1 door reset=%s targets-present=%llu records-removed=%llu infection-controller-door-records-reset=%llu records-preserved=%llu entries-before/after=%llu/%llu",
        result.Succeeded ? "verified" : "failed",
        static_cast<unsigned long long>(result.TargetsPresent),
        static_cast<unsigned long long>(result.RecordsRemoved),
        static_cast<unsigned long long>(result.RecordsUpdated),
        static_cast<unsigned long long>(result.RecordsPreserved),
        static_cast<unsigned long long>(result.EntriesBefore),
        static_cast<unsigned long long>(result.EntriesAfter));
    if (result.Succeeded)
    {
        return true;
    }

    cancelFinalePreparation = true;
    LOG_ERROR("Replay: FE1 reset denied before generator commit; door batch failed verification");
    return false;
#else
    (void)doors;
    (void)cancelFinalePreparation;
    return false;
#endif
}

/** Emits one bounded summary of the generator record mutation result. */
void ReplayNativeBindings::LogTimelineDeviceCommitResult(
    const Replay::ReplayTimelineDeviceRegeneration::CommitResult& result)
{
    LOG_INFO("Replay: backup generator record reset=%s removed=%s removal-attempted=%s post-state-verified=%s entries-before/after=%llu/%llu unrelated-preserved=%llu",
        result.Succeeded ? "verified" : "failed",
        result.RecordRemoved ? "yes"
            : result.TargetWasPresent ? "not-verified" : "no-op-already-absent",
        result.RemovalAttempted ? "yes" : "no",
        result.PostStateVerified ? "yes" : "no",
        static_cast<unsigned long long>(result.EntriesBefore),
        static_cast<unsigned long long>(result.EntriesAfter),
        static_cast<unsigned long long>(result.UnrelatedEntriesPreserved));
}

/** Prepares the generator record, infection, and foundable batches without mutating them. */
bool ReplayNativeBindings::PrepareRegenerationBatches(SDK::UWorld* world,
    void* entityManager, std::size_t selectedEnemyTargets,
    Replay::ReplayTimelineDeviceRegeneration& timelineDevice,
    Replay::ReplayDoorRegeneration& doors,
    Replay::ReplayInfectionRegeneration& infections,
    Replay::ReplayFoundableRegeneration& foundables, bool disableDoorResets,
    bool& cancelFinalePreparation)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto* gameState = world == nullptr ? nullptr : static_cast<SDK::ACrGameStateBase*>(world->GameState);
    if (!ConfirmNoResidentBackupGenerator(world))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: FE1 reset denied before live mutation; backup generator residency is present or could not be verified");
        return false;
    }

    if (!disableDoorResets && !ConfirmNoResidentFE1Doors(world))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: FE1 reset denied before live mutation; a native FE1 door is resident or door-cell residency could not be verified");
        return false;
    }

    if (!PrepareTimelineAndDoorBatches(gameState, timelineDevice, doors,
        disableDoorResets, cancelFinalePreparation))
    {
        return false;
    }

    return PrepareEncounterRegenerationBatches(world, entityManager,
        selectedEnemyTargets, infections, foundables, disableDoorResets,
        cancelFinalePreparation);
#else
    (void)world;
    (void)entityManager;
    (void)selectedEnemyTargets;
    (void)timelineDevice;
    (void)doors;
    (void)infections;
    (void)foundables;
    (void)disableDoorResets;
    (void)cancelFinalePreparation;
    return false;
#endif
}

/** Prepares the generator and optional door records without changing persistent state. */
bool ReplayNativeBindings::PrepareTimelineAndDoorBatches(
    SDK::ACrGameStateBase* gameState,
    Replay::ReplayTimelineDeviceRegeneration& timelineDevice,
    Replay::ReplayDoorRegeneration& doors, bool disableDoorResets,
    bool& cancelFinalePreparation)
{
#ifdef MODLOADER_CLIENT_BUILD
    LOG_INFO("Replay: facility reset backup generator record preparation starting");
    if (!timelineDevice.Prepare(gameState))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: FE1 reset denied before live mutation; backup generator record preparation failed");
        return false;
    }

    if (disableDoorResets)
    {
        LOG_INFO("Replay: FE1 door regeneration skipped by Debug.DisableDoorResets; other reset stages continue");
    }
    else if (!doors.Prepare(gameState))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: FE1 reset denied before live mutation; complete door batch preparation failed");
        return false;
    }

    return true;
#else
    (void)gameState;
    (void)timelineDevice;
    (void)doors;
    (void)disableDoorResets;
    (void)cancelFinalePreparation;
    return false;
#endif
}

/** Stages cysts, optional door-controller records, and foundable inventories before mutation. */
bool ReplayNativeBindings::PrepareEncounterRegenerationBatches(SDK::UWorld* world,
    void* entityManager, std::size_t selectedEnemyTargets,
    Replay::ReplayInfectionRegeneration& infections,
    Replay::ReplayFoundableRegeneration& foundables,
    bool disableDoorResets, bool& cancelFinalePreparation)
{
#ifdef MODLOADER_CLIENT_BUILD
    LOG_INFO("Replay: facility reset infection regeneration preparation starting; selected ordinary enemy targets=%llu",
        static_cast<unsigned long long>(selectedEnemyTargets));
    if (!infections.Prepare(world, !disableDoorResets))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: FE1 reset denied before live mutation; complete infection preparation failed");
        return false;
    }

    LOG_INFO("Replay: facility reset foundable regeneration preparation starting; selected ordinary enemy targets=%llu",
        static_cast<unsigned long long>(selectedEnemyTargets));
    if (!foundables.Prepare(world, entityManager))
    {
        cancelFinalePreparation = true;
        LOG_WARN("Replay: FE1 reset denied before live mutation; complete foundable preparation failed");
        return false;
    }

    return true;
#else
    (void)world;
    (void)entityManager;
    (void)selectedEnemyTargets;
    (void)infections;
    (void)foundables;
    (void)disableDoorResets;
    (void)cancelFinalePreparation;
    return false;
#endif
}

/** Denies the reset if the authored generator actor is resident in either FE1 cell. */
bool ReplayNativeBindings::ConfirmNoResidentBackupGenerator(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || world->Levels.Num() == 0)
    {
        return false;
    }

    for (SDK::ULevel* level : world->Levels)
    {
        if (level == nullptr || level->OwningWorld != world)
        {
            return false;
        }

        std::string packageName;
        if (!GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        if (packageName != "03JM1CC1FKTV1XF8LLAK33GZ6"
            && packageName != "AYOFNATHQWXWUMWFVMYXDQWOB")
        {
            continue;
        }

        if (!InspectBackupGeneratorCellActors(&level->Actors))
        {
            return false;
        }
    }

    return true;
#else
    (void)world;
    return false;
#endif
}

/** Denies door mutation unless the three cells containing persistent FE1 doors are unloaded. */
bool ReplayNativeBindings::ConfirmNoResidentFE1Doors(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (world == nullptr || world->Levels.Num() == 0)
    {
        return false;
    }

    for (SDK::ULevel* level : world->Levels)
    {
        if (level == nullptr || level->OwningWorld != world)
        {
            return false;
        }

        std::string packageName;
        if (!GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        const bool doorCell = packageName == "03JM1CC1FKTV1XF8LLAK33GZ6"
            || packageName == "AYOFNATHQWXWUMWFVMYXDQWOB"
            || packageName == "3805HNIVPJ4QZD0DISUJO4TOI";
        if (doorCell && !InspectFE1DoorCellActors(&level->Actors))
        {
            return false;
        }
    }

    return true;
#else
    (void)world;
    return false;
#endif
}

/** Searches only the supplied FE1 cell for a resident native door actor. */
bool ReplayNativeBindings::InspectFE1DoorCellActors(
    const UC::TArray<SDK::AActor*>* actors)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actors == nullptr)
    {
        return false;
    }

    for (SDK::AActor* actor : *actors)
    {
        if (actor == nullptr)
        {
            continue;
        }

        if (actor->Class == nullptr || IsActorClass(actor, "CrMegamachineDoor"))
        {
            return false;
        }
    }

    return true;
#else
    (void)actors;
    return false;
#endif
}

/** Searches one validated FE1 level's actor array for the exact generator GUID. */
bool ReplayNativeBindings::InspectBackupGeneratorCellActors(
    const UC::TArray<SDK::AActor*>* actors)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actors == nullptr)
    {
        return false;
    }

    for (SDK::AActor* actor : *actors)
    {
        if (actor == nullptr)
        {
            continue;
        }

        if (actor->Class == nullptr)
        {
            return false;
        }

        if (IsActorClass(actor, "CrMegamachineTimelineDevice"))
        {
            SDK::FGuid guid{};
            if (!ReadTimelineDeviceGuid(actor, &guid)
                || Replay::ReplayTimelineDeviceRegeneration::IsGeneratorGuid(guid))
            {
                return false;
            }
        }
    }

    return true;
#else
    (void)actors;
    return false;
#endif
}

/** Reads one timeline actor's authored GUID through ModLoader object properties. */
bool ReplayNativeBindings::ReadTimelineDeviceGuid(SDK::AActor* actor, SDK::FGuid* guid)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actor == nullptr || guid == nullptr || _self == nullptr || _self->hooks == nullptr
        || _self->hooks->ObjectProperties == nullptr || !_self->hooks->ObjectProperties->IsReady())
    {
        return false;
    }

    auto* properties = _self->hooks->ObjectProperties;
    PluginPropertyHandle property = properties->FindPropertyOnObject(actor, "Guid");
    if (property == nullptr || properties->GetPropertySize(property) != sizeof(SDK::FGuid))
    {
        return false;
    }

    char structName[64]{};
    if (!properties->GetPropertyStructTypeName(property, structName, sizeof(structName))
        || std::strcmp(structName, "Guid") != 0)
    {
        return false;
    }

    void* rawGuid = properties->GetPropertyRawPtr(actor, property);
    if (rawGuid == nullptr)
    {
        return false;
    }

    *guid = *static_cast<const SDK::FGuid*>(rawGuid);
    return true;
#else
    (void)actor;
    (void)guid;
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

/** Counts reset-selected identities in the authoritative live set. */
std::size_t ReplayNativeBindings::CountFinishedCatalogGuids(const void* finishedSpawnerGuids,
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
        if (ShouldResetFinishedSpawnerGuid(static_cast<std::uint32_t>(guid.A),
            static_cast<std::uint32_t>(guid.B), static_cast<std::uint32_t>(guid.C),
            static_cast<std::uint32_t>(guid.D), disableCommonAliens))
        {
            ++count;
        }
    }

    return count;
}

/** Selects reset records and preserves every Debug-suppressed non-finale alien identity. */
bool ReplayNativeBindings::ShouldResetFinishedSpawnerGuid(std::uint32_t a, std::uint32_t b,
    std::uint32_t c, std::uint32_t d, bool disableCommonAliens)
{
    if (!ReplaySpawnerCatalog::ContainsGuid(a, b, c, d))
    {
        return false;
    }

#ifdef _DEBUG
    if (disableCommonAliens
        && ReplaySpawnerCatalog::IsNonFinaleAlienSpawnerGuid(a, b, c, d))
    {
        return false;
    }
#else
    (void)disableCommonAliens;
#endif

    return true;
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

/** Inspects SDK-validated ULevel::Actors only in the authoritative world's loaded levels. */
bool ReplayNativeBindings::InspectCatalogActorResidency(SDK::UWorld* world,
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
        if (!GetLevelCellPackageName(level, &packageName))
        {
            return false;
        }

        if (!ReplaySpawnerCatalog::IsRelevantCookedCell(packageName))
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
bool ReplayNativeBindings::InspectOneResidentLevelActors(const UC::TArray<SDK::AActor*>* actors,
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
    (void)actors;
    (void)selectedGuids;
    (void)residentCatalogActors;
    return false;
#endif
}

/** Captures all live finished identities not selected for same-batch removal. */
std::vector<std::array<std::uint32_t, 4>> ReplayNativeBindings::SnapshotPreservedFinishedGuids(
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
        if (!ShouldResetFinishedSpawnerGuid(words[0], words[1], words[2], words[3],
            disableCommonAliens))
        {
            preservedGuids.push_back(words);
        }
    }

    return preservedGuids;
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

/** Removes one coordinated target batch and verifies all selected and preserved records. */
bool ReplayNativeBindings::ApplyFinishedSpawnerReset(SDK::UWorld* world,
    SDK::UMassEnemySpawnSubsystem* subsystem, void* finishedSpawnerGuids,
    const std::vector<std::array<std::uint32_t, 4>>& selectedGuids,
    const std::vector<std::array<std::uint32_t, 4>>& preservedGuids,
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

/** Verifies the coordinated removal without consulting saved-data copies. */
bool ReplayNativeBindings::VerifyFinishedSpawnerReset(SDK::UWorld* world,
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
    const bool completionKnown = IsForgottenEngineActive(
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

/** Limits replay card denial to the three FE1 card doors before powered entrance access. */
bool ReplayNativeBindings::ShouldRestrictRedKeycardShortcut(
    const SDK::ACrMegamachineDoor* door)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (door == nullptr || _self == nullptr || !ReplayConfig::IsEnabled())
    {
        return false;
    }

#ifdef _DEBUG
    if (ReplayConfig::ReadDisableDoorResets(_self))
    {
        return false;
    }
#endif

    SDK::UWorld* world = CurrentWorld();
    return IsRedKeycardShortcutGuid(door->Guid)
        && IsRedKeycardReplayArmed(world)
        && !IsControlCenterEntranceOpened(world);
#else
    (void)door;
    return false;
#endif
}

/** Matches the three verified FE1 RedKeycard shortcut and Tech Stations doors. */
bool ReplayNativeBindings::IsRedKeycardShortcutGuid(const SDK::FGuid& guid)
{
    return GetRedKeycardShortcutIndex(guid) >= 0;
}

/** Returns the fixed slot for one of the three exact FE1 RedKeycard door GUIDs.
 * @param guid Native persistent identity being matched.
 * @return Slot 0-2 for a selected door, or -1 when the GUID is unrelated.
 */
int32_t ReplayNativeBindings::GetRedKeycardShortcutIndex(const SDK::FGuid& guid)
{
    const std::uint32_t guidA = static_cast<std::uint32_t>(guid.A);
    const std::uint32_t guidB = static_cast<std::uint32_t>(guid.B);
    const std::uint32_t guidC = static_cast<std::uint32_t>(guid.C);
    const std::uint32_t guidD = static_cast<std::uint32_t>(guid.D);
    if (guidA == 0x53A59276u && guidB == 0x43619895u
            && guidC == 0x1A646899u && guidD == 0xF7910F14u)
    {
        return 0;
    }

    if (guidA == 0x67ADD916u && guidB == 0x471E88C5u
        && guidC == 0x31D60994u && guidD == 0xE42C44C0u)
    {
        return 1;
    }

    if (guidA == 0x7BAED904u && guidB == 0x4523A8E5u
        && guidC == 0x3011F4B5u && guidD == 0x162A6C87u)
    {
        return 2;
    }

    return -1;
}

/** Uses global Active and the local station record, without adding replay persistence. */
bool ReplayNativeBindings::IsRedKeycardReplayArmed(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto* gameState = world == nullptr ? nullptr
        : static_cast<SDK::ACrGameStateBase*>(world->GameState);
    SDK::FMegamachineTimelineDeviceSaveData* stationRecord = nullptr;
    bool globalActive = false;
    if (world == nullptr || world->NetDriver != nullptr || gameState == nullptr
        || gameState->Role != SDK::ENetRole::ROLE_Authority
        || !IsForgottenEngineActive(gameState, &globalActive) || !globalActive
        || !ReadStationRecord(gameState, &stationRecord) || stationRecord == nullptr)
    {
        return false;
    }

    const SDK::ECrMegamachineDeviceState state = stationRecord->State;
    const bool coreRequired = !stationRecord->bWasActivated
        && state == SDK::ECrMegamachineDeviceState::MissingParts
        && stationRecord->CurrentTime == 0.0f;
    const bool resetReady = stationRecord->bWasActivated
        && state == SDK::ECrMegamachineDeviceState::ReadyToStart
        && stationRecord->CurrentTime == 0.0f;
    const bool finaleInProgress = stationRecord->bWasActivated
        && (state == SDK::ECrMegamachineDeviceState::Starting
        || state == SDK::ECrMegamachineDeviceState::AlienFormDetected
        || state == SDK::ECrMegamachineDeviceState::Running);
    return coreRequired || resetReady || finaleInProgress;
#else
    (void)world;
    return false;
#endif
}

/** Reads the persistent historical-open bit, then the validated resident actor if needed. */
bool ReplayNativeBindings::IsControlCenterEntranceOpened(SDK::UWorld* world)
{
#ifdef MODLOADER_CLIENT_BUILD
    auto* gameState = world == nullptr ? nullptr
        : static_cast<SDK::ACrGameStateBase*>(world->GameState);
    if (gameState == nullptr)
    {
        return false;
    }

    SDK::FGuid entranceGuid{};
    entranceGuid.A = static_cast<std::int32_t>(0xE3981523u);
    entranceGuid.B = static_cast<std::int32_t>(0x4CA1BD94u);
    entranceGuid.C = static_cast<std::int32_t>(0x176167A4u);
    entranceGuid.D = static_cast<std::int32_t>(0x7100C537u);
    auto entry = gameState->MegamachineDoors.Find(entranceGuid, EqualGuid);
    if (entry != end(gameState->MegamachineDoors) && entry->Value().bWasOpened)
    {
        return true;
    }

    SDK::ACrMegamachineDoor* entrance = nullptr;
    bool wasOpened = false;
    return FindResidentPoweredEntrance(world, &entrance)
        && ReadLiveDoorWasOpened(entrance, &wasOpened) && wasOpened;
#else
    (void)world;
    return false;
#endif
}

/** Reads the matched live historical-open byte from a currently validated door actor.
 * @param door The borrowed actor returned by the resident FE1 lookup.
 * @param wasOpened Receives the native historical-open flag when the binding is valid.
 * @return True when the field contract is resolved and the value was read.
 */
bool ReplayNativeBindings::ReadLiveDoorWasOpened(
    const SDK::ACrMegamachineDoor* door, bool* wasOpened)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (door == nullptr || wasOpened == nullptr || door->Class == nullptr
        || !IsActorClass(door, "CrMegamachineDoor") || g_liveDoorWasOpenedOffset < 0
        || g_liveDoorWasOpenedSize != sizeof(bool)
        || static_cast<std::size_t>(g_liveDoorWasOpenedOffset)
            > sizeof(SDK::ACrMegamachineDoor) - sizeof(bool))
    {
        return false;
    }

    const auto* actorBytes = reinterpret_cast<const std::uint8_t*>(door);
    const auto fieldOffset = static_cast<std::size_t>(g_liveDoorWasOpenedOffset);
    *wasOpened = actorBytes[fieldOffset] != 0;
    return true;
#else
    (void)door;
    (void)wasOpened;
    return false;
#endif
}

/** Returns the native card result except while a retained card would open an FE1 shortcut early. */
bool __fastcall ReplayNativeBindings::HasRequiredCardDetour(
    SDK::ACrMegamachineDoor* door)
{
#ifdef MODLOADER_CLIENT_BUILD
    const bool restrictionActive = ShouldRestrictRedKeycardShortcut(door);
    bool nativeValidationCalled = false;
    bool nativeValidationResult = false;
    if (!restrictionActive && g_originalHasRequiredCard != nullptr)
    {
        nativeValidationCalled = true;
        nativeValidationResult = g_originalHasRequiredCard(door);
    }

#if defined(_DEBUG)
    const int32_t doorIndex = door == nullptr ? -1
        : GetRedKeycardShortcutIndex(door->Guid);
    if (doorIndex >= 0)
    {
        RedKeycardDiagnosticSnapshot snapshot{};
        CollectRedKeycardDiagnosticEvidence(door, restrictionActive, &snapshot);
        snapshot.nativeValidationCalled = nativeValidationCalled ? 1 : 0;
        snapshot.nativeValidationResult = nativeValidationCalled
            ? (nativeValidationResult ? 1 : 0) : -1;
        ReportRedKeycardDiagnostic(doorIndex, snapshot);
    }
#endif
    return !restrictionActive && nativeValidationCalled && nativeValidationResult;
#else
    (void)door;
    return false;
#endif
}

#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
/** Reads persistent and live entrance evidence for one exact card decision without using it.
 * @param queriedDoor Exact native card door currently being validated by the existing hook.
 * @param restrictionActive The already-computed Replay decision, used only in diagnostics.
 * @param snapshot Receives scalar door and entrance state; no actor reference is retained.
 */
void ReplayNativeBindings::CollectRedKeycardDiagnosticEvidence(
    SDK::ACrMegamachineDoor* queriedDoor, bool restrictionActive,
    RedKeycardDiagnosticSnapshot* snapshot)
{
    if (queriedDoor == nullptr || snapshot == nullptr)
    {
        return;
    }

    snapshot->valid = true;
    snapshot->restrictionActive = restrictionActive;
    snapshot->queriedDoorState = static_cast<std::int8_t>(queriedDoor->GetState());
    SDK::UWorld* world = CurrentWorld();
    if (world == nullptr || world->GameState == nullptr)
    {
        return;
    }

    auto* gameState = static_cast<SDK::ACrGameStateBase*>(world->GameState);
    SDK::FGuid entranceGuid{};
    entranceGuid.A = static_cast<std::int32_t>(0xE3981523u);
    entranceGuid.B = static_cast<std::int32_t>(0x4CA1BD94u);
    entranceGuid.C = static_cast<std::int32_t>(0x176167A4u);
    entranceGuid.D = static_cast<std::int32_t>(0x7100C537u);
    auto entry = gameState->MegamachineDoors.Find(entranceGuid, EqualGuid);
    snapshot->persistentRecord = entry == end(gameState->MegamachineDoors) ? 0 : 1;
    if (entry != end(gameState->MegamachineDoors))
    {
        snapshot->savedWasOpened = entry->Value().bWasOpened ? 1 : 0;
    }

    SDK::ACrMegamachineDoor* entrance = nullptr;
    if (!FindResidentPoweredEntrance(world, &entrance))
    {
        snapshot->entranceActorResident = 0;
        return;
    }

    snapshot->entranceActorResident = 1;
    snapshot->entranceState = static_cast<std::int8_t>(entrance->GetState());
    bool liveWasOpened = false;
    if (ReadLiveDoorWasOpened(entrance, &liveWasOpened))
    {
        snapshot->liveWasOpened = liveWasOpened ? 1 : 0;
    }
}

#endif

#ifdef MODLOADER_CLIENT_BUILD
/** Finds the unique powered entrance only in its verified resident FE1 cell.
 * @param world Current authoritative world supplied by the existing hook path.
 * @param entrance Receives a borrowed actor pointer valid only for this call chain.
 * @return True only when exactly one matching actor is resident in the verified cell.
 */
bool ReplayNativeBindings::FindResidentPoweredEntrance(SDK::UWorld* world,
    SDK::ACrMegamachineDoor** entrance)
{
    SDK::UWorld* currentWorld = CurrentWorld();
    if (world == nullptr || world != currentWorld || entrance == nullptr)
    {
        return false;
    }

    *entrance = nullptr;
    std::size_t matches = 0;
    for (SDK::ULevel* level : world->Levels)
    {
        FindPoweredEntranceInLevel(world, level, entrance, &matches);
    }

    if (matches != 1)
    {
        *entrance = nullptr;
        return false;
    }

    return true;
}

/** Confirms cell membership and actor identity before exposing a borrowed entrance pointer.
 * @param world Current world whose level list is inspected.
 * @param level One level already supplied by that world's loaded level array.
 * @param entrance Receives the exact matching actor if found.
 * @param matches Counts exact entrance GUID matches across inspected levels.
 */
void ReplayNativeBindings::FindPoweredEntranceInLevel(SDK::UWorld* world,
    SDK::ULevel* level, SDK::ACrMegamachineDoor** entrance, std::size_t* matches)
{
    std::string packageName;
    if (world == nullptr || level == nullptr || entrance == nullptr || matches == nullptr
        || !IsLevelResidentInWorld(world, level)
        || !GetLevelCellPackageName(level, &packageName)
        || packageName != "03JM1CC1FKTV1XF8LLAK33GZ6")
    {
        return;
    }

    SDK::FGuid entranceGuid{};
    entranceGuid.A = static_cast<std::int32_t>(0xE3981523u);
    entranceGuid.B = static_cast<std::int32_t>(0x4CA1BD94u);
    entranceGuid.C = static_cast<std::int32_t>(0x176167A4u);
    entranceGuid.D = static_cast<std::int32_t>(0x7100C537u);
    for (int32_t index = 0; index < level->Actors.Num(); ++index)
    {
        SDK::AActor* actor = level->Actors.operator[](index);
        if (actor == nullptr || actor->Class == nullptr
            || !IsActorClass(actor, "CrMegamachineDoor"))
        {
            continue;
        }

        auto* candidate = static_cast<SDK::ACrMegamachineDoor*>(actor);
        if (!EqualGuid(candidate->Guid, entranceGuid))
        {
            continue;
        }

        ++*matches;
        *entrance = candidate;
    }
}
#endif

#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)

/** Emits one line per changed observation for the selected FE1 card door.
 * @param doorIndex Fixed slot corresponding to one of the three exact card-door GUIDs.
 * @param snapshot Scalar decision and state values to compare and report.
 */
void ReplayNativeBindings::ReportRedKeycardDiagnostic(int32_t doorIndex,
    const RedKeycardDiagnosticSnapshot& snapshot)
{
    if (doorIndex < 0 || doorIndex >= static_cast<int32_t>(_lastRedKeycardDiagnostics.size()))
    {
        return;
    }

    auto& previous = _lastRedKeycardDiagnostics[doorIndex];
    if (previous.valid && previous.restrictionActive == snapshot.restrictionActive
        && previous.persistentRecord == snapshot.persistentRecord
        && previous.savedWasOpened == snapshot.savedWasOpened
        && previous.entranceActorResident == snapshot.entranceActorResident
        && previous.liveWasOpened == snapshot.liveWasOpened
        && previous.entranceState == snapshot.entranceState
        && previous.queriedDoorState == snapshot.queriedDoorState
        && previous.nativeValidationCalled == snapshot.nativeValidationCalled
        && previous.nativeValidationResult == snapshot.nativeValidationResult)
    {
        return;
    }

    previous = snapshot;
    const char* doorGuids[]{
        "53A59276-43619895-1A646899-F7910F14",
        "67ADD916-471E88C5-31D60994-E42C44C0",
        "7BAED904-4523A8E5-3011F4B5-162A6C87"
    };
    LOG_INFO("Replay: FE1 RedKeycard decision door=%s replay=%s entrance-record=%d saved-bWasOpened=%d entrance-resident=%d live-bWasOpened=%d entrance-state=%d queried-door-state=%d native-validation=%s result=%d",
        doorGuids[doorIndex], snapshot.restrictionActive ? "denied" : "forwarded",
        snapshot.persistentRecord, snapshot.savedWasOpened,
        snapshot.entranceActorResident, snapshot.liveWasOpened,
        snapshot.entranceState, snapshot.queriedDoorState,
        snapshot.nativeValidationCalled == 1 ? "forwarded" : "not-called",
        snapshot.nativeValidationResult);
}

#endif

#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
/** Clears and invalidates the pending native creation timer for an exact Debug target. */
void ReplayNativeBindings::SuppressNonEventSpawner(SDK::ACrAISpawner* spawner, SDK::UWorld* world,
    const SDK::FGuid& spawnerGuid)
{
    if (!ReplaySpawnerCatalog::IsNonFinaleAlienSpawnerGuid(static_cast<std::uint32_t>(spawnerGuid.A),
        static_cast<std::uint32_t>(spawnerGuid.B), static_cast<std::uint32_t>(spawnerGuid.C),
        static_cast<std::uint32_t>(spawnerGuid.D)) || world == nullptr || world != CurrentWorld()
        || world->NetDriver != nullptr || spawner->Role != SDK::ENetRole::ROLE_Authority
        || !IsActorClass(spawner, "AbstractMassEnemySpawner") || !ReplayConfig::IsEnabled()
        || !ReplayConfig::ReadDisableCommonAliens(_self))
    {
        return;
    }

    auto& timer = static_cast<SDK::AAbstractMassEnemySpawner*>(spawner)->CreateMassEntityTimer;
    if (timer.Handle == 0)
    {
        return;
    }
    void* manager = g_getWorldTimerManager(world);
    if (manager != nullptr && g_findTimer(manager, timer) != nullptr)
    {
        g_clearTimer(manager, timer);
        timer.Handle = 0;
        if (!_debugSuppressionReported)
        {
            _debugSuppressionReported = true;
            LOG_INFO("Replay: Debug alien suppression effective; cancelled the first native creation timer for a verified non-finale FE1 spawner; all 110 verified non-finale targets are eligible and timeline-owned finale targets remain excluded");
        }
    }
}
#endif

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
#ifdef _DEBUG
    SuppressNonEventSpawner(spawner, actorWorld, spawnerGuid);
#endif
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

/** Queues one post-tick scan after all four original finale actors begin play. */
void ReplayNativeBindings::ObserveFacilityTimelineBeginPlay(SDK::AActor* actor)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (!_finaleReplayPrepared || _finaleReplayWorld == nullptr || actor == nullptr
        || _finaleActorEvaluationQueued || _self == nullptr || _self->hooks == nullptr
        || _self->hooks->Engine == nullptr || _self->hooks->Engine->PostToGameThread == nullptr)
    {
        return;
    }

    std::string packageName;
    SDK::ULevel* level = nullptr;
    if (!RecordFinaleActorBeginPlay(actor, &level, &packageName))
    {
        return;
    }

    _finaleActorEvaluationQueued = true;
    LOG_INFO("Replay: station and all three original wave BeginPlay callbacks observed in cell=%s; queueing resident rearm",
        packageName.c_str());
    _self->hooks->Engine->PostToGameThread(RunPendingFinaleActorInitialization,
        level);
#else
    (void)actor;
#endif
}

/** Records one exact finale callback role and its shared callback-supplied level. */
bool ReplayNativeBindings::RecordFinaleActorBeginPlay(SDK::AActor* actor,
    SDK::ULevel** levelForContinuation, std::string* packageName)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (actor == nullptr || actor->Class == nullptr || levelForContinuation == nullptr
        || packageName == nullptr)
    {
        return false;
    }

    std::uint8_t actorBit = 0;
    if (actor->Class->GetName() == "BP_EngineControlStation_Sequencer_C")
    {
        actorBit = 0x01;
    }
    else
    {
        const int32_t childIndex = GetFinaleChildTimelineIndex(actor);
        if (childIndex >= 0)
        {
            actorBit = static_cast<std::uint8_t>(1u << (childIndex + 1));
        }
    }

    if (actorBit == 0)
    {
        return false;
    }

    SDK::UWorld* world = _finaleReplayWorld;
    SDK::ULevel* level = actor->GetLevel();
    if (level == nullptr || level->OwningWorld != world
        || !GetLevelCellPackageName(level, packageName)
        || *packageName != "3805HNIVPJ4QZD0DISUJO4TOI")
    {
        LOG_WARN("Replay: finale BeginPlay actor denied; its direct level relationship is not the expected original generated cell");
        _finaleReplayPrepared = false;
        return false;
    }

    if (_finaleReplayLevel != nullptr && _finaleReplayLevel != level)
    {
        if (IsLevelResidentInWorld(world, _finaleReplayLevel))
        {
            LOG_WARN("Replay: finale BeginPlay actors resolved to more than one resident level");
            _finaleReplayPrepared = false;
            return false;
        }

        _finaleActorBeginPlayMask = 0;
    }

    _finaleReplayLevel = level;
    _finaleActorBeginPlayMask = static_cast<std::uint8_t>(_finaleActorBeginPlayMask | actorBit);
    *levelForContinuation = level;
    return _finaleActorBeginPlayMask == 0x0F;
#else
    (void)actor;
    (void)levelForContinuation;
    (void)packageName;
    return false;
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

/** Reads the SDK-declared SpawnerGuid from the supplied live native spawner. */
bool ReplayNativeBindings::ReadSpawnerGuid(const SDK::ACrAISpawner* spawner,
    SDK::FGuid* spawnerGuid)
{
    if (spawner == nullptr || spawnerGuid == nullptr)
    {
        return false;
    }

    *spawnerGuid = spawner->SpawnerGuid;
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

    if (world == nullptr || world == _finaleReplayWorld)
    {
        _finaleReplayAttempted = false;
        _finaleReplayPrepared = false;
        _finaleActorEvaluationQueued = false;
        _finaleChildTimelineMask = 0;
        _finaleReplayLevel = nullptr;
        _finaleActorBeginPlayMask = 0;
        _finaleReplayWorld = nullptr;
    }
}
