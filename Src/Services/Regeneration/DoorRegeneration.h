/**
 * Stages native door records and applies the supplied removal or in-place state.
 * Native progression continues to own later transitions.
 */
#pragma once

#include <array>
#include <optional>
#include <span>
#include <cstddef>
#include <cstdint>
#include <vector>

struct IPluginSelf;

namespace SDK
{
    class ACrGameStateBase;
    struct FGuid;
    struct FMegamachineDoorSaveData;
}

namespace Replay
{
    /** Carries the five native fields to restore in place. */
    struct DoorInitialState
    {
        std::uint8_t StateInside;
        std::uint8_t StateOutside;
        bool WasOpened;
        bool ExternalLock;
        bool WasUnlocked;
    };

    /** Identifies a door to remove or to restore in place if a state is supplied. */
    struct DoorResetTarget
    {
        std::array<std::uint32_t, 4> Guid;
        std::optional<DoorInitialState> InitialState;
    };

    /** Owns a staged door-record batch until the facility reset boundary commits it. */
    class DoorRegeneration final
    {
    public:
        /** Summarizes one verified batch removal while retaining no actor objects. */
        struct CommitResult
        {
            bool Succeeded = false;
            std::size_t EntriesBefore = 0;
            std::size_t EntriesAfter = 0;
            std::size_t TargetsPresent = 0;
            std::size_t RecordsRemoved = 0;
            std::size_t RecordsUpdated = 0;
            std::size_t RecordsPreserved = 0;
        };

        /** Retains ModLoader's reflected property service for one reset attempt. */
        DoorRegeneration(IPluginSelf* self, std::span<const DoorResetTarget> targets);

        /** Validates gameState's map and snapshots every native door record before mutation.
         * @param gameState Authoritative owner of the facility door persistence map.
         * @return True when the complete map and all targets are safely staged.
         */
        bool Prepare(SDK::ACrGameStateBase* gameState);

        /** Confirms the current reflected map still matches its staged snapshot.
         * @return True only when the owner, map address, keys, and all saved fields match.
         */
        bool ValidatePreparedState() const;

        /** Removes or updates each supplied target using its authored action.
         * @return Counts and postcondition result for the staged mutation.
         */
        CommitResult Commit();

    private:
        using GuidWords = std::array<std::uint32_t, 4>;

        /** Copies a GUID and all five save fields without using map mutation. */
        struct DoorRecordSnapshot
        {
            GuidWords Guid{};
            std::uint8_t StateInside = 0;
            std::uint8_t StateOutside = 0;
            bool WasOpened = false;
            bool ExternalLock = false;
            bool WasUnlocked = false;
        };

        /** Reads and sorts every native door record from the reflected map.
         * @param records Receives the complete, GUID-sorted record snapshot.
         * @return True when the reflected map is valid and has unique keys.
         */
        bool ReadMapSnapshot(std::vector<DoorRecordSnapshot>* records) const;

        /** Validates the reflected FGuid key and door-data value layouts.
         * @param mapProperty Reflected property expected to be MegamachineDoors.
         * @return True when property kinds, sizes, and struct identities match.
         */
        bool ValidateMapProperties(void* mapProperty) const;

        /** Captures live entries and rejects duplicate GUIDs or invalid map storage.
         * @param records Receives every key and all five saved door fields.
         * @return True when all map entries were read and validated.
         */
        bool ReadMapEntries(std::vector<DoorRecordSnapshot>* records) const;

        /** Appends one native map entry after copying its GUID and saved fields.
         * @param records Destination snapshot; duplicate GUIDs are rejected.
         * @param guid Native map key to copy.
         * @param data Native saved value whose five fields are copied.
         * @return True when the entry is valid and unique in records.
         */
        static bool AppendUniqueRecordSnapshot(
            std::vector<DoorRecordSnapshot>* records,
            const SDK::FGuid& guid,
            const SDK::FMegamachineDoorSaveData& data);

        /** Finds the current sparse index for one GUID and rejects duplicate matches.
         * @param guid Target key to find in the current map.
         * @param internalIndex Receives the current slot, or -1 when absent.
         * @return True when zero or one matching entry exists and the map is readable.
         */
        bool FindCurrentDoorIndex(const GuidWords& guid, std::int32_t* internalIndex) const;

        /** Applies one target's native record reset after revalidating its current key slot.
         * @param target Selected GUID and optional in-place state.
         * @param result Accumulates removal or infected-record reset counts.
         * @return True when the current entry is absent or its validated mutation succeeds.
         */
        bool ApplyTargetReset(const DoorResetTarget& target, CommitResult* result);

        /** Compares a native GUID to copied target words without engine wrappers. */
        static bool MatchesGuid(const SDK::FGuid& guid, const GuidWords& words);

        /** Compares two full native door-record snapshots. */
        static bool EqualRecords(const DoorRecordSnapshot& left,
            const DoorRecordSnapshot& right);

        /** Compares two ordered record batches, including every saved field. */
        static bool RecordsEqual(const std::vector<DoorRecordSnapshot>& left,
            const std::vector<DoorRecordSnapshot>& right);

        /** Checks whether one GUID belongs to the independently resettable catalog. */
        const DoorResetTarget* FindTarget(const GuidWords& guid) const;

        /** Applies the verified initial state for guid to native door data.
         * @param initialState Authored values supplied for this target.
         * @param data Native persistent value to update.
         * @return True when the value is updated; false when data is null.
         */
        static bool ApplyInitialState(const DoorInitialState& initialState,
            SDK::FMegamachineDoorSaveData* data);

        /** Counts the catalog records present in a captured map snapshot. */
        std::size_t CountPresentTargets(
            const std::vector<DoorRecordSnapshot>& records) const;

        /** Verifies infected states and unrelated records while other targets are absent. */
        bool VerifyPostResetRecords(
            const std::vector<DoorRecordSnapshot>& recordsAfter,
            const std::vector<DoorRecordSnapshot>& recordsBefore) const;

        std::span<const DoorResetTarget> _targets;
        IPluginSelf* _self = nullptr;
        SDK::ACrGameStateBase* _gameState = nullptr;
        void* _property = nullptr;
        void* _map = nullptr;
        std::vector<DoorRecordSnapshot> _recordsBefore;
        std::size_t _targetRecordsBefore = 0;
        bool _prepared = false;
    };
}
