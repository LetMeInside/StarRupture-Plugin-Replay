/**
 * Stages and removes one selected timeline save entry.
 * The operation uses the shared native representation and preserves every unrelated device record.
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

struct IPluginSelf;

namespace SDK
{
    class ACrGameStateBase;
    struct FGuid;
}

namespace Replay
{
    /** Owns the staged removal of the selected timeline device record. */
    class TimelineDeviceRegeneration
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
        TimelineDeviceRegeneration(IPluginSelf* self, std::array<std::uint32_t, 4> targetGuid);


        /** Validates and snapshots the exact map entry before any reset component commits. */
        bool Prepare(SDK::ACrGameStateBase* gameState);

        /** Confirms the live map still matches the prepared key and entry snapshot. */
        bool ValidatePreparedState() const;

        /** Re-snapshots unrelated map keys after another prepared target is removed. */
        bool RefreshAfterMapMutation(SDK::ACrGameStateBase* gameState,
            const std::array<std::uint32_t, 4>& removedGuid);

        /** Confirms the prepared target key is absent after its commit. */
        bool VerifyTargetAbsent() const;

        /** Confirms the committed map retains exactly its prepared unrelated entries. */
        bool VerifyUnrelatedEntries() const;

        /** Removes only the target key and verifies unrelated keys remain present. */
        CommitResult Commit();

        /** Identifies the supplied target without calling SDK GetGuid wrappers. */
        static bool MatchesGuid(const SDK::FGuid& guid, const std::array<std::uint32_t, 4>& words);


        /** Reuses the resolved native map helper for another validated reflected map. */
        static bool RemoveMapEntry(void* mapProperty, void* map, std::int32_t internalIndex);

    private:
        using GuidWords = std::array<std::uint32_t, 4>;

        /** Reads the reflected map and captures the target index and unrelated GUIDs. */
        bool ReadMapSnapshot(std::size_t* entryCount,
            std::int32_t* targetInternalIndex,
            std::vector<GuidWords>* unrelatedGuids) const;

        /** Reads the target's mapped native state, time, and activation values. */
        bool ReadTargetValue(std::int32_t internalIndex, std::uint8_t* state,
            float* time, bool* activated) const;

        /** Confirms that the exact target value still matches its preflight snapshot. */
        bool TargetValueMatches(std::int32_t internalIndex) const;

        /** Validates the reflected key/value types and returns their native properties. */
        bool ValidateMapProperties(void* mapProperty, void** keyProperty, void** valueProperty) const;

        /** Walks map keys with their engine layout and snapshots all non-target GUIDs. */
        bool ReadMapEntries(void* mapProperty, void* keyProperty, std::size_t* entryCount,
            std::int32_t* targetInternalIndex, std::vector<GuidWords>* unrelatedGuids) const;

        /** Records the target slot or copies one unrelated GUID key. */
        bool ReadMapEntryKey(const void* key, const SDK::FGuid& targetGuid,
            std::int32_t internalIndex, std::int32_t* targetInternalIndex,
            std::vector<GuidWords>* unrelatedGuids) const;

        GuidWords _targetGuid;
        IPluginSelf* _self = nullptr;
        SDK::ACrGameStateBase* _gameState = nullptr;
        void* _property = nullptr;
        void* _map = nullptr;
        std::size_t _entryCount = 0;
        bool _targetPresent = false;
        bool _prepared = false;
        bool _targetValueKnown = false;
        std::uint8_t _targetState = 0;
        float _targetTime = 0.0f;
        bool _targetActivated = false;
        std::vector<GuidWords> _unrelatedGuids;

    };
}
