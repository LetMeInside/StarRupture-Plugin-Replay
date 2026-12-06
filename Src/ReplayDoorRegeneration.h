/**
 * Stages the verified FE1 door batch, removes ordinary records, and restores
 * native infection-barrier state for seven authored controller-linked doors.
 * Finale sequences retain control of later transitions after authored-state restoration.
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
    struct FMegamachineDoorSaveData;
}

namespace Replay
{
    /** Owns a staged FE1 door-record batch until the facility reset boundary commits it. */
    class ReplayDoorRegeneration final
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
        explicit ReplayDoorRegeneration(IPluginSelf* self);

        /** Validates gameState's map and snapshots every native door record before mutation.
         * @param gameState Authoritative owner of the facility door persistence map.
         * @return True when the complete map and all FE1 targets are safely staged.
         */
        bool Prepare(SDK::ACrGameStateBase* gameState);

        /** Confirms the current reflected map still matches its staged snapshot.
         * @return True only when the owner, map address, keys, and all saved fields match.
         */
        bool ValidatePreparedState() const;

        /** Removes ordinary targets and restores infection barriers for seven linked doors.
         * @return Counts and postcondition result for the staged mutation.
         */
        CommitResult Commit();

        /** Returns the number of FE1 doors selected by the verified runtime GUID catalog.
         * @return The fixed number of independently resettable targets.
         */
        static std::size_t TargetCount();

    private:
        using GuidWords = std::array<std::uint32_t, 4>;

        /** CL-130045 EDoorState::Malfunction underlying value from the saved door struct. */
        static constexpr std::uint8_t InfectedDoorStateValue = 2;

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

        /** Returns all 34 verified FE1 GUIDs, including finale-sequence-owned doors.
         * @return A stable reference to the compile-time reset catalog.
         */
        static const std::array<GuidWords, 34>& TargetGuids();

        /** Returns all seven FE1 doors referenced by infection-clearance controllers. */
        static const std::array<GuidWords, 7>& InfectionControllerDoorGuids();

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
         * @param guid Verified FE1 target GUID selected for this reset.
         * @param result Accumulates removal or infected-record reset counts.
         * @return True when the current entry is absent or its validated mutation succeeds.
         */
        bool ApplyTargetReset(const GuidWords& guid, CommitResult* result);

        /** Compares a native GUID to copied target words without engine wrappers. */
        static bool MatchesGuid(const SDK::FGuid& guid, const GuidWords& words);

        /** Compares two full native door-record snapshots. */
        static bool EqualRecords(const DoorRecordSnapshot& left,
            const DoorRecordSnapshot& right);

        /** Compares two ordered record batches, including every saved field. */
        static bool RecordsEqual(const std::vector<DoorRecordSnapshot>& left,
            const std::vector<DoorRecordSnapshot>& right);

        /** Checks whether one GUID belongs to the independently resettable FE1 catalog. */
        static bool IsTargetGuid(const GuidWords& guid);

        /** Checks whether one GUID is targeted by a verified FE1 infection controller. */
        static bool IsInfectionControllerDoorGuid(const GuidWords& guid);

        /** Blocks interaction from either side until native infection clearance runs. */
        static void SetInfectedDoorInitialState(DoorRecordSnapshot* record);

        /** Applies the verified initial state for guid to native door data.
         * @param guid Selected infected-door identity.
         * @param data Native persistent value to update.
         * @return True when the value is updated; false when data is null.
         */
        static bool ApplyInfectedDoorInitialState(const GuidWords& guid,
            SDK::FMegamachineDoorSaveData* data);

        /** Counts the catalog records present in a captured map snapshot. */
        static std::size_t CountPresentTargets(
            const std::vector<DoorRecordSnapshot>& records);

        /** Verifies infected states and unrelated records while other targets are absent. */
        static bool VerifyPostResetRecords(
            const std::vector<DoorRecordSnapshot>& recordsAfter,
            const std::vector<DoorRecordSnapshot>& recordsBefore);

        IPluginSelf* _self = nullptr;
        SDK::ACrGameStateBase* _gameState = nullptr;
        void* _property = nullptr;
        void* _map = nullptr;
        std::vector<DoorRecordSnapshot> _recordsBefore;
        std::size_t _targetRecordsBefore = 0;
        bool _prepared = false;
    };
}
