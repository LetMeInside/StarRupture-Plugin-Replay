/** Resolves Replay's existing version-map, fingerprint and native field contracts. */
#include "Fingerprints.h"
#include "plugin.h"

#ifdef MODLOADER_CLIENT_BUILD
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "MassEntity_structs.hpp"
#include "MassAIPrototypeEnemyRuntime_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")
#endif

namespace Replay
{
#ifdef MODLOADER_CLIENT_BUILD
namespace
{
    using CrAISpawnRequestSet = SDK::TSet<UC::TPair<SDK::FCrAISpawnRequestHandle,
        SDK::FCrAISpawnRequestData>>;

    using OwnershipMap = SDK::TMap<SDK::FCrMassPersistentEntityID, SDK::FCrFoundableEntitySpawnData>;
    using ExecutedSet = SDK::TSet<SDK::FGuid>;

    PluginFieldCandidate g_liveDoorWasOpenedRows[]{
        { 130045, 0x32A, sizeof(bool), 0, nullptr }
    };
    PluginFieldCandidate g_liveFinishedSpawnerGuidRows[]{
        { 130045, 0x90, 0x50, 0, nullptr }
    };
    PluginFieldCandidate g_massEntityManagerRows[]{
        { 130045, 0x38, 0x10, 0, nullptr }
    };
    PluginFieldCandidate g_spawnRequestsRows[]{
        { 130045, 0x30, sizeof(CrAISpawnRequestSet), 0, nullptr }
    };
    constexpr std::int32_t ClientBuild = 130045;
    constexpr std::int32_t EntityRegistrationsCandidateOffset = 0x90;
    constexpr std::int32_t ExecutedSpawnerGuidsCandidateOffset = 0x1D0;

    constexpr char MainEngineCompletedPattern[] =
        "48 81 EC 88 00 00 00 48 89 9C 24 98 00 00 00 48 8B D9";
    constexpr char FlowExecutePattern[] =
        "48 8B C4 55 56 41 57 48 8D 68 A1 48 81 EC 90 00 00 00 80 B9 AC 00 00 00 00";
    constexpr char FlowDeactivatePattern[] =
        "48 8B C4 48 89 58 08 48 89 70 10 57 48 83 EC 60 33 F6 48 8D 99 80 00 00 00";
    constexpr char PopupExecutePattern[] =
        "40 56 57 48 81 EC 98 00 00 00 48 83 79 40 00 48 8B F2 48 8B F9";
    constexpr char WaitFlowEventExecutePattern[] =
        "48 89 5C 24 18 55 56 57 48 8D 6C 24 B9 48 81 EC C0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 37 80 3D ?? ?? ?? ?? 00 48 8B FA 48 8B D9 74 ?? 48 85 D2 74 ?? 48 8B CA E8 ?? ?? ?? ?? 48 89 7B 50";
    constexpr char ShowInfoPopupWindowPattern[] =
        "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 E9 48 81 EC D8 00 00 00 48 8B 75 7F";
    constexpr char TextureCreateTransientPattern[] =
        "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 A0 48 81 EC 60 01 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 50 4C 8B AD C0 00 00 00 44 8B E1 41 0F B6 C0 44 8B FA 88 44 24 50 49 8B D9";
    constexpr char UObjectAddRefPattern[] =
        "40 53 48 83 EC 30 8B 59 0C 85 DB 79 ?? 4C 8D 0D ?? ?? ?? ?? 41 B8 0D 04 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 48 8B 05 ?? ?? ?? ?? 3B D8 0F 8D ?? ?? ?? ?? 48 89 74 24 40 48 89 7C 24 48 8B FB C1 EF 10 0F B7 F3 3B D8 7D ?? 85 DB 79 ?? 4C 8D 0D ?? ?? ?? ?? 89 5C 24 20 41 B8 2C 03 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 8B 05 ?? ?? ?? ?? 3B F8 72 ?? 89 44 24 28 4C 8D 0D ?? ?? ?? ?? 41 B8 2D 03 00 00 89 7C 24 20 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 8B 05 ?? ?? ?? ?? 3B D8 7C ?? 89 44 24 28 4C 8D 0D ?? ?? ?? ?? 41 B8 2E 03 00 00 89 5C 24 20 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 48 8B 05 ?? ?? ?? ?? 48 8B 1C F8 48 8B 7C 24 48 48 85 DB 75 ?? 4C 8D 0D ?? ?? ?? ?? 41 B8 30 03 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 48 8D 0C 76 48 8B 74 24 40 48 8D 1C CB 48 85 DB 75 ?? 4C 8D 0D ?? ?? ?? ?? 41 B8 4B 03 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC EB ?? 33 DB F0 FF 43 14 8B 43 08 0F BA E0 1D 72 ?? BA 00 00 00 20 48 8B CB 48 83 C4 30 5B E9 ?? ?? ?? ?? 48 83 C4 30 5B C3 CC CC CC CC CC CC CC CC CC CC CC CC CC CC 48 89 5C 24 10 57 48 83 EC 20 48 8B 02 48 8B FA 48 8B D9 48 8D 51 78 45 33 C9 45 33 C0 48 8B CF FF 90 88 00 00 00 F6 43 10 01 74 ?? 48 8B 43 10 48 83 E0 FE EB ?? 33 C0 80 3D ?? ?? ?? ?? 00 48 89 44 24 30 74 ?? 48 85 C0 74 ?? 48 8B C8 E8 ?? ?? ?? ?? 48 8B 44 24 30 48 85 C0 74 ?? 48 8B 07";
    constexpr char UObjectReleaseRefPattern[] =
        "80 3D ?? ?? ?? ?? 00 0F 84 ?? ?? ?? ?? C3 CC CC 40 53 55 56 57 41 54 41 56 41 57 48 83 EC 50 48 8B EA 4C 8B F9 48 8B D1 49 8B D8 48 8D 4C 24 30 E8 ?? ?? ?? ?? 4D 8B 67 08 49 8D 77 08 4D 63 77 10 49 8B FC 49 C1 E6 04 4D 03 F4 4D 3B E6 74 ?? 33 C0 88 84 24 90 00 00 00 48 39 5F 08 75 ?? 88 84 24 98 00 00 00 48 85 ED 74 ?? 48 8B CF 88 84 24 A0 00 00 00 E8 ?? ?? ?? ?? 48 3B E8 74 ?? 48 83 C7 10 49 3B FE 75 ?? 49 8D 77 08 41 B0 01 48 8D 94 24 A8 00 00 00 48 8B CE E8 ?? ?? ?? ?? 48 8D 4C 24 30 E8 ?? ?? ?? ?? 48 83 C4 50 41 5F 41 5E 41 5C 5F 5E 5D 5B C3 49 2B FC 49 8D 77 08 48 C1 FF 04 83 FF FF 74 ?? 48 63 56 08 48 8D 5E 08 33 C0 8B CF F7 D1 48 8B EE C1 E9 1F 3B FA 0F 4C C1 85 C0 75 ?? 48 89 54 24 28 4C 8D 0D ?? ?? ?? ?? 48 63 CF 48 8D 15 ?? ?? ?? ?? 48 89 4C 24 20 41 B8 2B 04 00 00 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 49 8D 6F 08 8B 0B BA 01 00 00 00 4C 8B 0E 8B C1 2B C7 FF C8 3B C2 0F 4F C2 85 C0 74 ?? 2B C8 4C 63 C0 48 63 D1 48 C1 E2 04 48 63 CF 49 03 D1 48 C1 E1 04 49 03 C9 49 C1 E0 04 E8 ?? ?? ?? ?? 48 8B F5 FF 0B E9 ?? ?? ?? ?? CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC 48 89 5C 24 18 55 48 83 EC 20 8B 41 08 48 8B EA 48 8B D9 3B 41 34 0F 84 ?? ?? ?? ?? 4C 8B C2 48 89 74 24 30 49 C1 E8 04 41 8B C0 48 89 7C 24 38 C1 E8 10 33 FF 41 33 C0 4C 8B 43 40 69 D0 6B CA EB 85 8B C2 C1 E8 0D 33 C2 69 C8 35 AE B2 C2 48 63 C1 8B D1 48 C1 EA 10 48 33 D0 8B 43 48 FF C8 48 63 C8 48 8D 43 38 48 23 D1 4D 85 C0 4C 0F 44 C0 41 8B 04 90 49 8D 34 90 83 F8 FF 74 ?? 66 90 48 63 C8 48 8D 14 89 48 8B 0B 48 39 2C D1 4C 8D 04 D1";
}
#endif

void Fingerprints::Resolve(IPluginSelf* self, IPluginHookScanner* scanner, ResolvedAddresses& addresses)
{
    addresses = {};
#ifdef MODLOADER_CLIENT_BUILD
    addresses.RequiredReady = self != nullptr && scanner != nullptr
        && ResolveRequired(self, scanner, addresses)
        && ResolvePresentation(self, scanner, addresses);
#else
    (void)self;
    (void)scanner;
    addresses.RequiredReady = true;
#endif
}

#ifdef MODLOADER_CLIENT_BUILD
std::uintptr_t Fingerprints::ResolveNativeAddress(IPluginHookScanner* scanner,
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

std::uintptr_t Fingerprints::ResolveNativeCallTarget(IPluginHookScanner* scanner,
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

bool Fingerprints::ResolveNativeField(IPluginHookScanner* scanner,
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

bool Fingerprints::BindExactField(IPluginHookScanner* scanner, IPluginSelf* self, const char* key, const char* type,
    const char* member, std::int32_t expectedOffset, std::uint32_t size, ResolvedNativeField& field)
{
    const PluginFieldCandidate candidate{130045, expectedOffset, size, 0, nullptr};
    ResolvedNativeField result{};
    if (!ResolveNativeField(scanner, self, key, type, member, PLUGIN_FIELD_NATIVE, size,
        expectedOffset, &candidate, 1, &result.Offset, &result.Size)
        || result.Offset != expectedOffset || result.Size != size)
    {
        return false;
    }
    field = result;
    return true;
}

bool Fingerprints::BindAddress(IPluginHookScanner* scanner, IPluginSelf* self,
    std::uintptr_t& address, const char* key, const char* pattern)
{
    address = ResolveNativeAddress(scanner, self, key, pattern, PLUGIN_SCAN_FUNCTION_START);
    return address != 0;
}

bool Fingerprints::ResolveMassAdmission(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    const bool retirementBindingsResolved = BindAddress(scanner, self,
        addresses.BatchDestroyMassEntities, "FMassEntityManager::BatchDestroyEntities",
        "48 89 54 24 10 53 56 57 41 54 41 55 41 56 41 57 48 83 EC 70 8B 41 68 48 8D")
        && BindAddress(scanner, self, addresses.GetSpawnerActiveAiCount,
            "UMassEnemyAiHandlerSubsystem::GetActiveAiCount",
            "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 48 8B DA 48 8B F1 48 8B CB BA 10 00 00 00 E8 1E BD 56 F8 4C 8B C3 48 8D 4E 30 8B D0 E8 B0 D1 67 F8 83")
        && BindAddress(scanner, self, addresses.EnemySpawnerFragmentType,
            "FMassEnemySpawnerFragment::StaticStruct",
            "48 83 EC 28 48 8B 05 BD 26 A1 05 48 85 C0 75 22 E8 4B 03 FE FF 48 8B D0 4C 8D 05 11 B7 03 04 48 8D 0D 0A 3F 00 00 E8 D5 42 AE F8 48 89 05 96 26 A1 05 48 83 C4 28 C3");
    addresses.GetMassEnemyAiHandlerSubsystem = ResolveNativeCallTarget(scanner, self,
            "UWorld::GetSubsystem<UMassEnemyAiHandlerSubsystem>",
            "48 89 5C 24 10 56 48 83 EC 20 0F B6 F2 48 8B D9 E8 ?? ?? ?? ?? 83 F8 03 74 ?? 80 BB 38 04 00 00 0A 75 ?? 48 8B CB 48 89 7C 24 30 E8 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 74 ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B D0 44 0F B6 C6 48 8B CF E8",
            PLUGIN_SCAN_FUNCTION_START, 0x33);
    addresses.GetMassEntitySubsystem = ResolveNativeAddress(scanner, self,
            "UWorld::GetSubsystem<UMassEntitySubsystem>", nullptr,
            PLUGIN_SCAN_FUNCTION_START);
    addresses.IsMassEntityValid = ResolveNativeAddress(scanner, self, "FMassEntityManager::IsEntityValid",
            nullptr, PLUGIN_SCAN_FUNCTION_START);
    const bool handlerMapResolved = ResolveNativeField(scanner, self,
        "UMassEnemyAiHandlerSubsystem::Spawners", "UMassEnemyAiHandlerSubsystem",
        "Spawners", PLUGIN_FIELD_FLAG_NONE,
        sizeof(SDK::TMap<SDK::FGuid, SDK::FMassEntityHandle>), 0x30,
        nullptr, 0, &addresses.HandlerSpawners.Offset, &addresses.HandlerSpawners.Size);
    const bool massEntityManagerResolved = ResolveNativeField(scanner, self,
        "UMassEntitySubsystem::EntityManager", "UMassEntitySubsystem", "EntityManager",
        PLUGIN_FIELD_NATIVE, 0x10, 0x38, g_massEntityManagerRows, 1,
        &addresses.MassEntityManager.Offset, &addresses.MassEntityManager.Size);
    return retirementBindingsResolved && addresses.GetMassEnemyAiHandlerSubsystem != 0
        && addresses.GetMassEntitySubsystem != 0 && addresses.IsMassEntityValid != 0
        && handlerMapResolved && addresses.HandlerSpawners.Offset >= 0
        && addresses.HandlerSpawners.Size == sizeof(SDK::TMap<SDK::FGuid, SDK::FMassEntityHandle>)
        && massEntityManagerResolved && addresses.MassEntityManager.Offset >= 0
        && addresses.MassEntityManager.Size == 0x10;
}

bool Fingerprints::ResolvePendingRequest(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.GetCrAISpawnRequestSubsystem = ResolveNativeCallTarget(scanner, self,
            "UWorld::GetSubsystem<UCrAISpawnRequestSubsystem>",
            "4C 89 4C 24 20 4C 89 44 24 18 48 89 54 24 10 55 53 56 57 41 54 41 56 41 57 48 8D AC 24 70 FC FF FF 48 81 EC 90 04 00 00 44 0F 29 B4 24 00 04 00 00 48 8B D9 F2 44 0F 10 B2 38 08 00 00 48 8B CA 66 45 0F 5A F6 4D 8B F9 49 8B F0 4C 8B F2 E8 ?? ?? ?? ?? 49 8B CE 48 8B F8 E8",
            PLUGIN_SCAN_FUNCTION_START, 0x59);
    const bool requestSetResolved = ResolveNativeField(scanner, self,
        "UCrAISpawnRequestSubsystem::Requests", "UCrAISpawnRequestSubsystem",
        "Requests", PLUGIN_FIELD_NATIVE, sizeof(CrAISpawnRequestSet), 0x30,
        g_spawnRequestsRows, 1, &addresses.SpawnRequests.Offset, &addresses.SpawnRequests.Size);
    return addresses.GetCrAISpawnRequestSubsystem != 0 && requestSetResolved
        && addresses.SpawnRequests.Offset >= 0
        && addresses.SpawnRequests.Size == sizeof(CrAISpawnRequestSet);
}

bool Fingerprints::ResolveOrdinarySpawner(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    // Keep the first class-specific static-class call fixed; the generic template body matches 135 instantiations.
    addresses.GetMassEnemySpawnSubsystem = ResolveNativeAddress(scanner, self, "UWorld::GetSubsystem<UMassEnemySpawnSubsystem>",
        "48 89 5C 24 08 57 48 83 EC 20 48 8D B9 F0 09 00 00 E8 8A EF FA FF 80 3D ?? ?? ?? ?? 00 48 8B D8 74 ?? 48 85 C0 74 ?? 48 8B C8 E8 ?? ?? ?? ?? EB ?? 48 85 DB 74 ?? E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8D 50 30 48 63 40 38 3B 43 38",
            PLUGIN_SCAN_FUNCTION_START);
    addresses.UnregisterExecutedSpawnerGuid = ResolveNativeAddress(scanner, self,
            "UMassEnemySpawnSubsystem::UnregisterExecutedMassEnemySpawnerGuid",
        "48 89 5C 24 10 57 48 83 EC 20 8B 42 04 48 8B DA 0B 42 08 48 8B F9 0B 02 0B 42 0C 0F 84 ?? ?? ?? ?? BA 10 00 00 00 48 8B CB E8 ?? ?? ?? ?? 48 81 C7 90 00 00 00 4C 8B C3 48 8B CF 8B D0 E8 ?? ?? ?? ?? 83 F8 FF 0F 84 ?? ?? ?? ?? 8B 47 08 3B 47 34 0F 84 ?? ?? ?? ?? BA 10 00 00 00",
            PLUGIN_SCAN_FUNCTION_START);
    const bool finishedSetResolved = ResolveNativeField(scanner, self,
        "UMassEnemySpawnSubsystem::FinishedSpawnerGuids", "UMassEnemySpawnSubsystem",
        "FinishedSpawnerGuids", PLUGIN_FIELD_NATIVE, sizeof(SDK::TSet<SDK::FGuid>), 0x90,
        g_liveFinishedSpawnerGuidRows, 1, &addresses.LiveFinishedSpawnerGuids.Offset,
        &addresses.LiveFinishedSpawnerGuids.Size);
    return addresses.GetMassEnemySpawnSubsystem != 0
        && addresses.UnregisterExecutedSpawnerGuid != 0 && finishedSetResolved
        && addresses.LiveFinishedSpawnerGuids.Offset >= 0
        && addresses.LiveFinishedSpawnerGuids.Size == sizeof(SDK::TSet<SDK::FGuid>);
}

bool Fingerprints::ResolveLiveDoorField(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.LiveDoorWasOpened.Offset = -1;
    addresses.LiveDoorWasOpened.Size = 0;
    const bool fieldResolved = ResolveNativeField(scanner, self,
        "ACrMegamachineDoor::bWasOpened", "ACrMegamachineDoor", "bWasOpened",
        PLUGIN_FIELD_NATIVE, sizeof(bool), 0x32A, g_liveDoorWasOpenedRows, 1,
        &addresses.LiveDoorWasOpened.Offset, &addresses.LiveDoorWasOpened.Size);
    return fieldResolved && addresses.LiveDoorWasOpened.Offset >= 0
        && addresses.LiveDoorWasOpened.Size == sizeof(bool)
        && static_cast<std::size_t>(addresses.LiveDoorWasOpened.Offset)
            <= sizeof(SDK::ACrMegamachineDoor) - sizeof(bool);
}

#ifdef _DEBUG
bool Fingerprints::ResolveDebugTimers(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.GetWorldTimerManager = ResolveNativeAddress(scanner, self, "UWorld::GetTimerManager",
            "48 8B 81 30 02 00 00 48 85 C0 74 08 48 8B 80 20 01 00 00 C3 48 8B 81 28",
            PLUGIN_SCAN_CODE);
    addresses.FindTimer = ResolveNativeAddress(scanner, self, "FTimerManager::FindTimer",
            "48 89 5C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8B F2 48 8B F9 E8 A6 BD",
            PLUGIN_SCAN_FUNCTION_START);
    addresses.ClearTimer = ResolveNativeAddress(scanner, self, "FTimerManager::InternalClearTimer",
            "48 89 5C 24 08 48 89 54 24 10 57 48 83 EC 20 48 8B DA 48 8B F9 E8 86 44",
            PLUGIN_SCAN_FUNCTION_START);
    return addresses.GetWorldTimerManager && addresses.FindTimer && addresses.ClearTimer;
}
#endif

bool Fingerprints::ResolveRequired(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    const bool liveDoorFieldResolved = ResolveLiveDoorField(self, scanner, addresses);

    addresses.IsPlayerInForgottenEngine = ResolveNativeAddress(scanner, self, "ACrCharacterPlayerBase::IsPlayerInForgottenEngine",
            nullptr, PLUGIN_SCAN_FUNCTION_START);
    addresses.GetGameplayTimeSeconds = ResolveNativeAddress(scanner, self,
        "UGameplayStatics::GetTimeSeconds",
        "48 83 EC 28 48 8B D1 41 B8 01 00 00 00 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 85 C0 74 ?? F2 0F 10 80 38 08 00 00 48 83 C4 28 C3 0F 57 C0 48 83 C4 28 C3",
        PLUGIN_SCAN_FUNCTION_START);
    addresses.GetWorldNumPlayerControllers = ResolveNativeAddress(scanner, self,
        "UWorld::GetNumPlayerControllers",
        "8B 81 78 02 00 00 C3 CC CC CC CC CC CC CC CC CC 48 83 C1 58 E9 ?? ?? ?? ??",
        PLUGIN_SCAN_CODE);
    addresses.GetWorldPlayerControllerIterator = ResolveNativeAddress(scanner, self,
        "UWorld::GetPlayerControllerIterator",
        "48 8D 81 70 02 00 00 C7 42 08 00 00 00 00 48 89 02 48 8B C2 C3",
        PLUGIN_SCAN_CODE);
    addresses.HasRequiredCard = ResolveNativeAddress(scanner, self,
        "ACrMegamachineDoor::HasRequiredCard",
        "48 89 5C 24 10 57 48 83 EC 20 48 8B B9 78 03 00 00 48 8B D9 48 85 FF 74 ?? E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8D 50 30 48 63 40 38 3B 47 38",
        PLUGIN_SCAN_FUNCTION_START);
    const bool massAdmissionBindingsResolved = ResolveMassAdmission(self, scanner, addresses);
    const bool requestBindingsResolved = ResolvePendingRequest(self, scanner, addresses);
    const bool spawnerBindingsResolved = ResolveOrdinarySpawner(self, scanner, addresses);
    const bool foundableBindingsResolved = ResolveFoundable(self, scanner, addresses);
    const bool infectionBindingsResolved = ResolveInfection(self, scanner, addresses);
    const bool timelineDeviceBindingsResolved = ResolveTimelineDevice(self, scanner, addresses);
    const bool centralCoreSpawnerBindingsResolved =
        ResolveMassSpawner(self, scanner, addresses);
    addresses.RequiredReady = addresses.IsPlayerInForgottenEngine != 0
        && addresses.GetGameplayTimeSeconds != 0
        && addresses.GetWorldNumPlayerControllers != 0
        && addresses.GetWorldPlayerControllerIterator != 0
        && addresses.HasRequiredCard != 0
        && spawnerBindingsResolved && massAdmissionBindingsResolved
        && requestBindingsResolved && foundableBindingsResolved && infectionBindingsResolved
        && timelineDeviceBindingsResolved && centralCoreSpawnerBindingsResolved
        && liveDoorFieldResolved;
#ifdef _DEBUG
    addresses.RequiredReady = ResolveDebugTimers(self, scanner, addresses) && addresses.RequiredReady;
#endif
    return addresses.RequiredReady;
}

bool Fingerprints::ResolveFoundableMass(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    return BindAddress(scanner, self, addresses.GetMassSaveSubsystem, "UWorld::GetSubsystem<UCrMassSaveSubsystem>",
            "48 89 5C 24 08 57 48 83 EC 20 48 8D B9 F0 09 00 00 E8 0A 4B EA FF 80 3D 95 02 FE 06 00 48 8B D8")
        && BindAddress(scanner, self, addresses.FoundableGetIds, "UWorld::GetSubsystem<UCrMassPersistentIDSubsystem>",
            "48 89 5C 24 08 57 48 83 EC 20 48 8D B9 F0 09 00 00 E8 1A E3 FF FF 80 3D 05 FC DC 07 00 48 8B D8")
        && BindAddress(scanner, self, addresses.FoundableBuilt, "FMassEntityManager::IsEntityBuilt",
            "48 89 5C 24 18 48 89 54 24 10 57 48 83 EC 40 48 8B DA 48 8B F9 E8 96 00 00 00 84 C0 75 4B 48 8D")
        && BindAddress(scanner, self, addresses.FoundableFragment, "FMassEntityManager::InternalGetFragmentDataPtr",
            "48 89 5C 24 18 48 89 74 24 20 48 89 54 24 10 57 48 83 EC 30 49 8B F0 48 8B DA 48 8B F9 E8 2E 04")
        && BindAddress(scanner, self, addresses.FoundableInventoryType, "FCrInventoryFragment::StaticStruct",
            "48 83 EC 28 48 8B 05 C5 90 3C 07 48 85 C0 75 22 E8 8B 47 EC FF 48 8B D0 4C 8D 05 A9 68 44 05 48")
        && BindAddress(scanner, self, addresses.FoundableFragmentType, "FCrMassFoundableFragment::StaticStruct",
            "48 83 EC 28 48 8B 05 6D 97 3B 07 48 85 C0 75 22 E8 BB 3D EB FF 48 8B D0 4C 8D 05 01 09 45 05 48")
        && BindAddress(scanner, self, addresses.FoundableWeakValid, "FWeakObjectPtr::IsValid",
            "48 89 5C 24 18 56 48 83 EC 30 83 79 04 00 48 8B F1 0F 84 43 01 00 00 8B 19 85 DB 0F 88 39 01 00 00 48 8B 05 9C CD C8 0C");
}

bool Fingerprints::ResolveFoundableStorage(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    return BindAddress(scanner, self, addresses.FoundableStorageType, "FCrItemsStorageContainer::StaticStruct",
            "48 83 EC 28 48 8B 05 4D 88 40 07 48 85 C0 75 22 E8 CB 66 F0 FF 48 8B D0 4C 8D 05 39 02 45 05 48")
        && BindAddress(scanner, self, addresses.FoundableInitialize, "UScriptStruct::InitializeStruct",
            "40 53 55 56 57 41 54 41 55 48 81 EC 88 00 00 00 48 8B 05 E9 4E CD 0C 48 33 C4 48 89 44 24 70 45")
        && BindAddress(scanner, self, addresses.FoundableCopy, "UScriptStruct::CopyScriptStruct",
            "44 89 4C 24 20 4C 89 44 24 18 48 89 54 24 10 53 55 56 41 55 41 56 48 83 EC 70 41 8B F1 4D 8B F0")
        && BindAddress(scanner, self, addresses.FoundableDestroy, "UScriptStruct::DestroyStruct",
            "4C 8B DC 55 56 41 55 48 81 EC B0 00 00 00 48 8B 05 8B 4B CE 0C 48 33 C4 48 89 84 24 80 00 00 00")
        && BindAddress(scanner, self, addresses.FoundableRemove, "FCrItemsStorageContainer::RemoveItem",
            "48 89 5C 24 18 48 89 6C 24 20 57 48 83 EC 60 41 8B E8 48 8B F9 E8 A6 65 FE FF 48 63 D8 83 FB FF")
        && BindAddress(scanner, self, addresses.FoundableMerge, "FCrItemsStorageContainer::MergeOrAddItem",
            "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57 48 83 EC 50 8B 81 10 01")
        && BindAddress(scanner, self, addresses.FoundableInitializeSlots, "UCrFoundableInitializationObserver::InitializeInventorySlots",
            "44 89 4C 24 20 44 89 44 24 18 55 53 56 57 41 55 41 56 41 57 48 8D 6C 24 B0 48 81 EC 50 01 00 00 48 8B F2 45 8B F0 45 0F AF F1 48 8D 55 40 33 FF 48 8B CE 45 8B F9 89 7C 24 54 45 8B E8 44 89 74 24 58 E8 F9")
        && BindAddress(scanner, self, addresses.FoundableAddSlot, "FCrItemsStorageContainer::AddSlot",
            "4C 8B DC 49 89 5B 08 49 89 6B 10 49 89 73 18 57 41 56 41 57 48 83 EC 50 48 8D 99 08 01 00 00 48 8B F9 48 8B 0B 48 8B F2")
        && BindAddress(scanner, self, addresses.FoundableDirty, "FFastArraySerializer::MarkArrayDirty",
            "48 89 5C 24 08 57 48 83 EC 30 8B 41 08 33 FF 48 8B D9 3B 41 34 74 3A E8 54 34 76 FB 8B 43 0C 48");
}

bool Fingerprints::ResolveFoundableItems(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    return BindAddress(scanner, self, addresses.FoundableGetItems, "UWorld::GetSubsystem<UAuItemDataBaseSubsystem>",
            "48 89 5C 24 08 57 48 83 EC 20 48 8D B9 F0 09 00 00 E8 DA 36 46 FF 80 3D D5 81 07 07 00 48 8B D8")
        && BindAddress(scanner, self, addresses.FoundableRegister, "UAuItemDataBaseSubsystem::AddItemDataBase",
            "40 53 48 83 EC 60 48 63 41 38 48 8D 59 30 48 8B 49 30 4C 8D 04 C1 49 3B C8 74 29 0F 1F 44 00 00")
        && BindAddress(scanner, self, addresses.FoundableGenerate, "FAuItemId::Generate",
            "40 53 48 83 EC 30 48 8B D9 48 8D 4C 24 20 E8 DD 4A BE FA 0F 10 00 48 8B C3 0F 11 03 48 83 C4 30");
}

bool Fingerprints::ResolveFoundable(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    return ResolveFoundableMass(self, scanner, addresses)
        && ResolveFoundableStorage(self, scanner, addresses)
        && ResolveFoundableItems(self, scanner, addresses)
        && BindExactField(scanner, self, "UCrMassSaveSubsystem::FoundableEntitiesSpawnData",
            "UCrMassSaveSubsystem", "FoundableEntitiesSpawnData", 0xE0,
            sizeof(OwnershipMap), addresses.FoundableOwnership);
}

bool Fingerprints::ResolveInfection(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    if (self == nullptr || scanner == nullptr)
    {
        return false;
    }

    addresses.SaveInfectionActorRawData = ResolveNativeAddress(scanner, self,
        "ACrGameStateBase::SaveInfectionActorRawData",
        "44 88 44 24 18 48 83 EC 38 8B 42 0C 0B 42 08 0B 42 04 0B 02 74 28",
        PLUGIN_SCAN_FUNCTION_START);
    return addresses.SaveInfectionActorRawData != 0;
}

bool Fingerprints::ResolveTimelineDevice(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.ConstructMapHelper = ResolveNativeAddress(scanner, self,
        "FScriptMapHelper::FScriptMapHelper(FMapProperty,Map)",
        "48 89 5C 24 08 57 48 83 EC 20 4C 8B 4A 70 48 8B D9 48 8B 4A 78 49 8B F8",
        PLUGIN_SCAN_FUNCTION_START);
    addresses.RemoveMapEntry = ResolveNativeAddress(scanner, self,
        "FScriptMapHelper::RemoveAt",
        "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 30 0F B6 41 30 41 8B F8 48",
        PLUGIN_SCAN_FUNCTION_START);
    return addresses.ConstructMapHelper != 0 && addresses.RemoveMapEntry != 0;
}

bool Fingerprints::ResolveMassSpawnerFunctions(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.RemoveExecutedGuid = ResolveNativeAddress(scanner, self,
        "TSet<FGuid,DefaultKeyFuncs<FGuid,0>,FDefaultSetAllocator>::Remove",
        "48 89 5C 24 18 57 48 83 EC 20 8B 41 08 48 8B FA 48 8B D9 3B 41 34 0F 84 ?? ?? ?? ?? BA 10 00 00 00 48 8B CF E8 87 38 30 FA 4C 8B 43 40 48 8D 53 38 48 63 4B",
        PLUGIN_SCAN_FUNCTION_START);
    return addresses.RemoveExecutedGuid != 0 && addresses.GetMassSaveSubsystem != 0;
}

bool Fingerprints::ResolveMassSpawnerFields(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    using EntityRegistry = SDK::TMap<SDK::FCrMassPersistentEntityID, SDK::FCrEntitySpawnData>;
    using ExecutedSet = SDK::TSet<SDK::FGuid>;
    const PluginFieldCandidate entityCandidate{ClientBuild, EntityRegistrationsCandidateOffset,
        sizeof(EntityRegistry), 0, nullptr};
    const PluginFieldCandidate executedCandidate{ClientBuild, ExecutedSpawnerGuidsCandidateOffset,
        sizeof(ExecutedSet), 0, nullptr};
    const bool entityRegistryResolved = ResolveNativeField(scanner, self,
            "UCrMassSaveSubsystem::Entities", "UCrMassSaveSubsystem", "Entities",
            PLUGIN_FIELD_NATIVE, sizeof(EntityRegistry), EntityRegistrationsCandidateOffset,
            &entityCandidate, 1, &addresses.MassEntities.Offset, &addresses.MassEntities.Size);
    const bool executedSetResolved = ResolveNativeField(scanner, self,
            "UCrMassSaveSubsystem::ExecutedSpawnersGuids", "UCrMassSaveSubsystem",
            "ExecutedSpawnersGuids", PLUGIN_FIELD_NATIVE, sizeof(ExecutedSet),
            ExecutedSpawnerGuidsCandidateOffset, &executedCandidate, 1,
            &addresses.ExecutedSpawnerGuids.Offset, &addresses.ExecutedSpawnerGuids.Size);
    return entityRegistryResolved && executedSetResolved
        && addresses.MassEntities.Size == sizeof(EntityRegistry)
        && addresses.ExecutedSpawnerGuids.Size == sizeof(ExecutedSet);
}

bool Fingerprints::ResolveMassSpawner(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    return ResolveMassSpawnerFunctions(self, scanner, addresses)
        && ResolveMassSpawnerFields(self, scanner, addresses);
}

bool Fingerprints::ResolvePresentation(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    return BindAddress(scanner, self, addresses.MainEngineCompleted,
            "ACrMegamachineMainEngine::OnCompleted", MainEngineCompletedPattern)
        && BindAddress(scanner, self, addresses.FlowExecute,
            "UCrFlowSubsystem::ExecuteFlow", FlowExecutePattern)
        && BindAddress(scanner, self, addresses.FlowDeactivate,
            "UCrFlowSubsystem::Deactivate", FlowDeactivatePattern)
        && BindAddress(scanner, self, addresses.PopupExecute,
            "UCrPopupWindowFlowEvent::Execute", PopupExecutePattern)
        && BindAddress(scanner, self, addresses.WaitFlowEventExecute,
            "UCrWaitFlowEvent::Execute", WaitFlowEventExecutePattern)
        && BindAddress(scanner, self, addresses.ShowInfoPopupWindow,
            "ACrPlayerControllerBase::ShowInfoPopupWindow", ShowInfoPopupWindowPattern)
        && ResolveArtwork(self, scanner, addresses);
}

bool Fingerprints::ResolveArtwork(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    return BindAddress(scanner, self, addresses.CreateTransientTexture,
            "UTexture2D::CreateTransient", TextureCreateTransientPattern)
        && BindAddress(scanner, self, addresses.RetainObject,
            "UObject::AddRef", UObjectAddRefPattern)
        && BindAddress(scanner, self, addresses.ReleaseObject,
            "UObject::ReleaseRef", UObjectReleaseRefPattern);
}
#endif
}
