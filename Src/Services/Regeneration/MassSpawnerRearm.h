/**
 * Rearms the authored Mass spawner Mass spawner through native save-owner state.
 * The helper only removes that spawner's executed GUID and never creates Mass entities.
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

struct IPluginSelf;

namespace SDK
{
    class UCrMassSaveSubsystem;
    class UStruct;
    class UWorld;
    struct FGuid;
}

namespace Replay
{
    /** Identifies the selected native Mass spawner and an observed preserved GUID. */
    struct MassSpawnerRearmTarget
    {
        std::array<std::uint32_t, 4> SpawnerGuid;
        std::array<std::uint32_t, 4> PreservedGuid;
        const wchar_t* EntityConfigPath;
        const char* NativeSpawnerClass;
    };

    /**
     * Stages an exact Mass registration and executed-GUID snapshot, then rearms
     * the original authored Target spawner after the rest of the coordinated reset.
     */
    class MassSpawnerRearm final
    {
    public:
        /** Retains the ModLoader identity used to resolve the matched Client bindings. */
        MassSpawnerRearm(IPluginSelf* self, const MassSpawnerRearmTarget& target);


        /** Captures the live Target registration and executed-set states without mutation. */
        bool Prepare(SDK::UWorld* world);

        /** Removes only the authored Target GUID and verifies every unrelated key remains. */
        bool Commit(SDK::UWorld* world);

    private:
        using GuidWords = std::array<std::uint32_t, 4>;



        /** Reads and sorts every authoritative executed GUID while identifying the two FE keys. */
        bool ReadExecutedSnapshot(std::vector<GuidWords>* guids, bool* targetExecuted,
            bool* preservedGuidExecuted, std::int32_t* nativeCount) const;

        /** Counts exact Mass spawner config records in the live ID-to-spawn-data registry. */
        bool ReadTargetEntityRecords(std::size_t* recordCount, std::int32_t* nativeCount) const;

        /** Detects the exact authored Target spawner in levels resident in the supplied world. */
        bool ReadResidentTargetSpawners(std::size_t* residentCount) const;

        /** Validates the executed-key, persistent-entity, and resident-source combinations. */
        bool ValidateAdmissionState();

        /** Verifies the coordinated boundary has retained the exact prepared owner snapshot. */
        bool VerifyPreparedSnapshot() const;

        /** Verifies the postcondition after the single native GUID removal. */
        bool VerifyPostCommit() const;

        /** Calls the matching native TSet removal with the exact authored Target spawner GUID. */
        std::int32_t RemoveTargetExecutedGuid() const;

        /** Reports a failed admission or mutation and returns false. */
        bool Fail(const char* reason) const;

#ifdef MODLOADER_CLIENT_BUILD
        /** Creates the exact authored Target spawner GUID value without object discovery. */
        SDK::FGuid TargetSpawnerGuid() const;
#endif

        /** Checks the reflected class chain for the native simple-building spawner base. */
        bool IsSpawnerClass(const SDK::UStruct* actorClass) const;

        /** Revalidates the world-thread context and all borrowed owner pointers. */
        bool ValidateContext(SDK::UWorld* world) const;

        /** Returns whether the serialized config path names the exact authored device config. */
        bool MatchesConfigPath(const wchar_t* path) const;

        /** Compares one native FGuid with the exact authored spawner identity. */
        bool MatchesSpawnerGuid(const SDK::FGuid& guid) const;

        /** Compares a native GUID to a captured four-word identity. */
        static GuidWords ToWords(const SDK::FGuid& guid);

        MassSpawnerRearmTarget _target;
        IPluginSelf* _self = nullptr;
        SDK::UWorld* _world = nullptr;
        SDK::UCrMassSaveSubsystem* _saveSubsystem = nullptr;
        void* _entityRegistrations = nullptr;
        void* _executedSpawnerGuids = nullptr;
        std::vector<GuidWords> _executedSnapshot;
        std::int32_t _entityRegistryCount = 0;
        std::size_t _targetEntityRecordCount = 0;
        std::size_t _residentTargetSpawnerCount = 0;
        std::int32_t _executedNativeCount = 0;
        bool _targetExecuted = false;
        bool _preservedGuidExecuted = false;
        bool _prepared = false;

    };
}
