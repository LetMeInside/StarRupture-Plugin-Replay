/** Declares Replay's callback-scoped native scanner and the value-only scan handoff. */
#pragma once

#include <cstddef>
#include <cstdint>

struct IPluginSelf;
struct IPluginHookScanner;
struct PluginFieldCandidate;

namespace Replay
{
/** Carries the offset and storage size returned for one native member. */
struct ResolvedNativeField
{
    std::int32_t Offset = -1;
    std::uint32_t Size = 0;
};

/** Carries validated scan results from OnPluginLoadHooks into PluginInit. */
struct ResolvedAddresses
{
    bool RequiredReady = false;
#ifdef MODLOADER_CLIENT_BUILD
    std::uintptr_t IsPlayerInForgottenEngine = 0;
    std::uintptr_t ReadActorNetMode = 0;
    std::uintptr_t GetGameplayTimeSeconds = 0;
    std::uintptr_t GetWorldNumPlayerControllers = 0;
    std::uintptr_t GetWorldPlayerControllerIterator = 0;
    std::uintptr_t GetMassEnemySpawnSubsystem = 0;
    std::uintptr_t GetMassEnemyAiHandlerSubsystem = 0;
    std::uintptr_t GetCrAISpawnRequestSubsystem = 0;
    std::uintptr_t GetMassEntitySubsystem = 0;
    std::uintptr_t IsMassEntityValid = 0;
    std::uintptr_t BatchDestroyMassEntities = 0;
    std::uintptr_t GetSpawnerActiveAiCount = 0;
    std::uintptr_t EnemySpawnerFragmentType = 0;
    std::uintptr_t UnregisterExecutedSpawnerGuid = 0;
    std::uintptr_t HasRequiredCard = 0;
    std::uintptr_t GetMassSaveSubsystem = 0;
    std::uintptr_t FoundableGetIds = 0;
    std::uintptr_t FoundableGetItems = 0;
    std::uintptr_t FoundableBuilt = 0;
    std::uintptr_t FoundableFragment = 0;
    std::uintptr_t FoundableInventoryType = 0;
    std::uintptr_t FoundableFragmentType = 0;
    std::uintptr_t FoundableStorageType = 0;
    std::uintptr_t FoundableInitialize = 0;
    std::uintptr_t FoundableCopy = 0;
    std::uintptr_t FoundableDestroy = 0;
    std::uintptr_t FoundableRemove = 0;
    std::uintptr_t FoundableMerge = 0;
    std::uintptr_t FoundableInitializeSlots = 0;
    std::uintptr_t FoundableAddSlot = 0;
    std::uintptr_t FoundableDirty = 0;
    std::uintptr_t FoundableGenerate = 0;
    std::uintptr_t FoundableRegister = 0;
    std::uintptr_t FoundableWeakValid = 0;
    std::uintptr_t SaveInfectionActorRawData = 0;
    std::uintptr_t ConstructMapHelper = 0;
    std::uintptr_t RemoveMapEntry = 0;
    std::uintptr_t RemoveExecutedGuid = 0;
    std::uintptr_t MainEngineCompleted = 0;
    std::uintptr_t FlowExecute = 0;
    std::uintptr_t FlowDeactivate = 0;
    std::uintptr_t PopupExecute = 0;
    std::uintptr_t WaitFlowEventExecute = 0;
    std::uintptr_t ShowInfoPopupWindow = 0;
    std::uintptr_t CreateTransientTexture = 0;
    std::uintptr_t RetainObject = 0;
    std::uintptr_t ReleaseObject = 0;
#ifdef _DEBUG
    std::uintptr_t GetWorldTimerManager = 0;
    std::uintptr_t FindTimer = 0;
    std::uintptr_t ClearTimer = 0;
#endif
    ResolvedNativeField LiveDoorWasOpened;
    ResolvedNativeField LiveFinishedSpawnerGuids;
    ResolvedNativeField HandlerSpawners;
    ResolvedNativeField MassEntityManager;
    ResolvedNativeField SpawnRequests;
    ResolvedNativeField FoundableOwnership;
    ResolvedNativeField MassEntities;
    ResolvedNativeField ExecutedSpawnerGuids;
#endif
};

/** Resolves the build-specific native contracts while the ModLoader scanner is valid. */
class Fingerprints final
{
public:
    /** Replaces addresses with this load's results without retaining self or scanner. */
    static void Resolve(IPluginSelf* self, IPluginHookScanner* scanner, ResolvedAddresses& addresses);

private:
#ifdef MODLOADER_CLIENT_BUILD
    /** Describes one compiled field or parameter layout that startup must verify. */
    struct CompiledFieldContract
    {
        const char* Key;
        const char* Type;
        const char* Member;
        std::int32_t Offset;
        std::uint32_t Size;
        bool Native;
    };

    /** Submits the required contracts without retaining scanner state or member addresses. */
    static bool VerifyCompiledFields(IPluginSelf* self, IPluginHookScanner* scanner,
        const CompiledFieldContract* contracts, std::size_t count);

    /** Checks the compiled world, level, player and authority members used by Client gameplay. */
    static bool VerifyCompiledWorldLayouts(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Checks the saved progression and live timeline and Flow members used by Client Replay. */
    static bool VerifyCompiledFacilityLayouts(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Checks the Mass storage, item and persistent registry members read by Client Replay. */
    static bool VerifyCompiledInventoryLayouts(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Checks native reflected invocation blocks used by Replay and generated SDK wrappers. */
    static bool VerifyNativeParameterLayouts(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Resolves a map key or a verified Client fallback, following the caller when an offset is supplied. */
    static std::uintptr_t ResolveNativeAddress(IPluginHookScanner* scanner,
        const IPluginSelf* self, const char* key, const char* pattern, int kind,
        std::int32_t followRel32At = -1);

    /** Resolves one field using its exact build, candidates and layout request. */
    static bool ResolveNativeField(IPluginHookScanner* scanner,
        const IPluginSelf* self, const char* key, const char* className, const char* member,
        std::uint32_t flags, std::uint32_t size, std::int32_t builtOffset,
        const PluginFieldCandidate* candidates, std::uint32_t candidateCount,
        std::int32_t* offset, std::uint32_t* resolvedSize);

    /** Validates the required offset and size for a private field. */
    static bool BindExactField(IPluginHookScanner* scanner, IPluginSelf* self, const char* key, const char* type,
        const char* member, std::int32_t expectedOffset, std::uint32_t size,
        const PluginFieldCandidate* candidates, std::uint32_t candidateCount, ResolvedNativeField& field);

    /** Requires loader size checks for the native aggregates that Replay passes, stores or indexes. */
    static bool VerifyNativeAggregateLayouts(IPluginSelf* self, IPluginHookScanner* scanner);

    /** Resolves a required function-start address into the foundable group. */
    static bool BindAddress(IPluginHookScanner* scanner, IPluginSelf* self,
        std::uintptr_t& address, const char* key, const char* pattern);

    /** Resolves a required address using its explicit supported scan kind. */
    static bool BindAddress(IPluginHookScanner* scanner, IPluginSelf* self,
        std::uintptr_t& address, const char* key, const char* pattern, int kind);

    /** Checks the Mass handler map, entity manager and validity primitive. */
    static bool ResolveMassAdmission(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the pending request subsystem and request-set layout. */
    static bool ResolvePendingRequest(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the native enemy finished set and per-GUID unregister operation. */
    static bool ResolveOrdinarySpawner(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the live door latch layout used by keycard validation. */
    static bool ResolveLiveDoorField(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

#ifdef _DEBUG
    /** Checks the three Client Debug timer primitives. */
    static bool ResolveDebugTimers(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);
#endif

    /** Collects required Client groups in their existing scan order. */
    static bool ResolveRequired(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks Mass inventory, fragment and object lifetime accessors. */
    static bool ResolveFoundableMass(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks native storage lifecycle, slot operations and replication bookkeeping. */
    static bool ResolveFoundableStorage(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks item database access and native identity generation. */
    static bool ResolveFoundableItems(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the foundable operation groups and exact private map offsets. */
    static bool ResolveFoundable(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the native GameState infection writer. */
    static bool ResolveInfection(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the native reflected map constructor and removal operations. */
    static bool ResolveTimelineDevice(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the Mass execution set removal and shared save subsystem accessor. */
    static bool ResolveMassSpawnerFunctions(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the Mass save registry and executed set field sizes. */
    static bool ResolveMassSpawnerFields(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Checks the native prerequisites for Mass spawner rearm. */
    static bool ResolveMassSpawner(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves every Client completion and text capability required by this build. */
    static bool ResolvePresentation(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Resolves all Client artwork operations required by this build. */
    static bool ResolveArtwork(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

#endif
};
}
