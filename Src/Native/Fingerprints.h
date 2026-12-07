/** Declares Replay's callback-scoped native scanner and the value-only scan handoff. */
#pragma once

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
    std::uintptr_t GetGameplayTimeSeconds = 0;
    std::uintptr_t GetMassEnemySpawnSubsystem = 0;
    std::uintptr_t GetMassEnemyAiHandlerSubsystem = 0;
    std::uintptr_t GetCrAISpawnRequestSubsystem = 0;
    std::uintptr_t GetMassEntitySubsystem = 0;
    std::uintptr_t IsMassEntityValid = 0;
    std::uintptr_t UnregisterExecutedSpawnerGuid = 0;
    std::uintptr_t HasRequiredCard = 0;
    std::uintptr_t GetMassSaveSubsystem = 0;
    std::uintptr_t FoundableGetIds = 0;
    std::uintptr_t FoundableGetItems = 0;
    std::uintptr_t FoundableValid = 0;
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
    std::uintptr_t ShowInfoPopupWindow = 0;
    std::uintptr_t FTextFromWideString = 0;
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
    ResolvedNativeField FoundableExecuted;
    ResolvedNativeField MassEntities;
    ResolvedNativeField MassExecuted;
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
    /** Looks up a version-map key, then uses its existing fallback pattern. */
    static std::uintptr_t ResolveNativeAddress(IPluginHookScanner* scanner,
        const IPluginSelf* self, const char* key, const char* pattern, int kind);

    /** Follows the verified relative call instruction from the matched caller. */
    static std::uintptr_t ResolveNativeCallTarget(IPluginHookScanner* scanner,
        const IPluginSelf* self, const char* key, const char* callerPattern,
        int kind, std::int32_t callInstructionOffset);

    /** Resolves one field using its exact build, candidates and layout request. */
    static bool ResolveNativeField(IPluginHookScanner* scanner,
        const IPluginSelf* self, const char* key, const char* className, const char* member,
        std::uint32_t flags, std::uint32_t size, std::int32_t builtOffset,
        const PluginFieldCandidate* candidates, std::uint32_t candidateCount,
        std::int32_t* offset, std::uint32_t* resolvedSize);

    /** Validates the required offset and size for a private field. */
    static bool BindExactField(IPluginHookScanner* scanner, IPluginSelf* self, const char* key, const char* type,
        const char* member, std::int32_t expectedOffset, std::uint32_t size, ResolvedNativeField& field);

    /** Returns one unique raw match and warns on misses without a required scan request. */
    static std::uintptr_t ResolveOptionalPresentationAddress(IPluginSelf* self,
        IPluginHookScanner* scanner, const char* key, const char* pattern);

    /** Resolves a required function-start address into the foundable group. */
    static bool BindAddress(IPluginHookScanner* scanner, IPluginSelf* self,
        std::uintptr_t& address, const char* key, const char* pattern);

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

    /** Collects optional Client popup and text addresses using warning-only scanning. */
    static void ResolvePresentation(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

    /** Collects optional texture creation, retain and release addresses independently. */
    static void ResolveArtwork(IPluginSelf* self, IPluginHookScanner* scanner,
        ResolvedAddresses& addresses);

#endif
};
}
