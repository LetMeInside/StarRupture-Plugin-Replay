/**
 * Rearms the authored FE1 Central Core Mass spawner through native save-owner state.
 * The helper only removes that spawner's executed GUID and never creates Mass entities.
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
    class UCrMassSaveSubsystem;
    class UStruct;
    class UWorld;
    struct FGuid;
}

namespace Replay
{
    /**
     * Stages an exact FE1 Mass registration and executed-GUID snapshot, then rearms
     * the original authored Core spawner after the rest of the coordinated reset.
     */
    class ReplayCentralCoreSpawnerRegeneration final
    {
    public:
        /** Retains the ModLoader identity used to resolve the matched Client bindings. */
        explicit ReplayCentralCoreSpawnerRegeneration(IPluginSelf* self);

        /** Resolves the exact Client set-removal primitive and Mass save-owner fields. */
        static bool ResolveBindings(IPluginSelf* self, IPluginHookScanner* scanner);

        /** Captures the live Core registration and executed-set states without mutation. */
        bool Prepare(SDK::UWorld* world);

        /** Removes only the authored Core GUID and verifies every unrelated key remains. */
        bool Commit(SDK::UWorld* world);

    private:
        using GuidWords = std::array<std::uint32_t, 4>;

        /** Resolves the executable set operation and native subsystem accessor. */
        static bool ResolveNativeFunctions(IPluginSelf* self, IPluginHookScanner* scanner);

        /** Resolves CL-130045 offsets for the live persistent registry and execution set. */
        static bool ResolveNativeFields(IPluginSelf* self, IPluginHookScanner* scanner);

        /** Reads and sorts every authoritative executed GUID while identifying the two FE keys. */
        bool ReadExecutedSnapshot(std::vector<GuidWords>* guids, bool* coreExecuted,
            bool* entryTerminalExecuted, std::int32_t* nativeCount) const;

        /** Counts exact Central Core config records in the live ID-to-spawn-data registry. */
        bool ReadCoreEntityRecords(std::size_t* recordCount, std::int32_t* nativeCount) const;

        /** Detects the exact authored Core spawner in levels resident in the supplied world. */
        bool ReadResidentCoreSpawners(std::size_t* residentCount) const;

        /** Validates the executed-key, persistent-entity, and resident-source combinations. */
        bool ValidateAdmissionState();

        /** Verifies the coordinated boundary has retained the exact prepared owner snapshot. */
        bool VerifyPreparedSnapshot() const;

        /** Verifies the postcondition after the single native GUID removal. */
        bool VerifyPostCommit() const;

        /** Calls the matching native TSet removal with the exact authored Core spawner GUID. */
        std::int32_t RemoveCoreExecutedGuid() const;

        /** Reports a failed admission or mutation and returns false. */
        bool Fail(const char* reason) const;

#ifdef MODLOADER_CLIENT_BUILD
        /** Creates the exact authored Core spawner GUID value without object discovery. */
        static SDK::FGuid CentralCoreSpawnerGuid();
#endif

        /** Checks the reflected class chain for the native simple-building spawner base. */
        static bool IsCoreSpawnerClass(const SDK::UStruct* actorClass);

        /** Revalidates the world-thread context and all borrowed owner pointers. */
        bool ValidateContext(SDK::UWorld* world) const;

        /** Returns whether the serialized config path names the exact authored FE1 device config. */
        static bool IsCentralCoreConfigPath(const wchar_t* path);

        /** Compares one native FGuid with the exact authored spawner identity. */
        static bool IsCentralCoreSpawnerGuid(const SDK::FGuid& guid);

        /** Compares a native GUID to a captured four-word identity. */
        static GuidWords ToWords(const SDK::FGuid& guid);

        IPluginSelf* _self = nullptr;
        SDK::UWorld* _world = nullptr;
        SDK::UCrMassSaveSubsystem* _saveSubsystem = nullptr;
        void* _entityRegistrations = nullptr;
        void* _executedSpawnerGuids = nullptr;
        std::vector<GuidWords> _executedSnapshot;
        std::int32_t _entityRegistryCount = 0;
        std::size_t _coreEntityRecordCount = 0;
        std::size_t _residentCoreSpawnerCount = 0;
        std::int32_t _executedNativeCount = 0;
        bool _coreExecuted = false;
        bool _entryTerminalExecuted = false;
        bool _prepared = false;

        static std::uintptr_t _removeExecutedSpawnerGuid;
        static std::uintptr_t _getMassSaveSubsystem;
        static std::int32_t _entityRegistrationsOffset;
        static std::int32_t _executedSpawnerGuidsOffset;
    };
}
