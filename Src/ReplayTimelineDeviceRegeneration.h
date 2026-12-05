/**
 * Stages and removes the authored backup generator's timeline save entry.
 * The operation is Client-only and preserves every unrelated device record.
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

struct IPluginSelf;
struct IPluginHookScanner;

namespace SDK
{
    class ACrGameStateBase;
    struct FGuid;
}

namespace Replay
{
    /** Owns the staged removal of the single authored FE1 backup generator record. */
    class ReplayTimelineDeviceRegeneration
    {
    public:
        /** Reports whether commit verified and whether it removed a saved record. */
        struct CommitResult
        {
            bool Succeeded = false;
            bool TargetWasPresent = false;
            bool RemovalAttempted = false;
            bool RecordRemoved = false;
            bool PostStateVerified = false;
            std::size_t EntriesBefore = 0;
            std::size_t EntriesAfter = 0;
            std::size_t UnrelatedEntriesPreserved = 0;
        };

        /** Retains the ModLoader property service needed for reflected native map access. */
        explicit ReplayTimelineDeviceRegeneration(IPluginSelf* self);

        /** Resolves the matched Client map-helper functions before reset callbacks are enabled. */
        static bool ResolveBindings(IPluginSelf* self, IPluginHookScanner* scanner);

        /** Validates and snapshots the exact map entry before any reset component commits. */
        bool Prepare(SDK::ACrGameStateBase* gameState);

        /** Confirms the live map still matches the prepared key and entry snapshot. */
        bool ValidatePreparedState() const;

        /** Removes only the generator key and verifies unrelated keys remain present. */
        CommitResult Commit();

        /** Identifies the one authored generator without calling SDK GetGuid wrappers. */
        static bool IsGeneratorGuid(const SDK::FGuid& guid);

    private:
        using GuidWords = std::array<std::uint32_t, 4>;

        /** Reads the reflected map and captures the target index and unrelated GUIDs. */
        bool ReadMapSnapshot(std::size_t* entryCount,
            std::int32_t* targetInternalIndex,
            std::vector<GuidWords>* unrelatedGuids) const;

        /** Validates the reflected key/value types and returns their native properties. */
        bool ValidateMapProperties(void* mapProperty, void** keyProperty, void** valueProperty) const;

        /** Walks map keys with their engine layout and snapshots all non-target GUIDs. */
        bool ReadMapEntries(void* mapProperty, void* keyProperty, std::size_t* entryCount,
            std::int32_t* targetInternalIndex, std::vector<GuidWords>* unrelatedGuids) const;

        /** Records the target slot or copies one unrelated GUID key. */
        bool ReadMapEntryKey(const void* key, const SDK::FGuid& targetGuid,
            std::int32_t internalIndex, std::int32_t* targetInternalIndex,
            std::vector<GuidWords>* unrelatedGuids) const;

        /** Invokes Unreal's reflected removal operation, including nested value destruction. */
        static bool RemoveMapEntry(void* mapProperty, void* map, std::int32_t internalIndex);

        /** Returns the stable authored GUID from the placed generator Blueprint default. */
#ifdef MODLOADER_CLIENT_BUILD
        static SDK::FGuid GeneratorGuid();
#endif

        IPluginSelf* _self = nullptr;
        SDK::ACrGameStateBase* _gameState = nullptr;
        void* _property = nullptr;
        void* _map = nullptr;
        std::size_t _entryCount = 0;
        bool _targetPresent = false;
        bool _prepared = false;
        std::vector<GuidWords> _unrelatedGuids;

        static std::uintptr_t _mapHelperConstructor;
        static std::uintptr_t _mapHelperRemoveAt;
    };
}
