/** Declares FE1's synchronous, read-only actor diagnostics. */
#pragma once

#include <string>
#include <cstdint>

#pragma push_macro("min")
#pragma push_macro("max")
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#include "plugin_interface.h"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace SDK
{
    class AActor;
    class ACrSimpleFoundableMassSpawner;
    class UMassEnemyAiHandlerSubsystem;
    struct FMassEntityHandle;
    class UWorld;
    struct FGuid;
}

namespace Replay
{
/** Reports FE1 authored actor properties during the supplying callback. */
class FE1Diagnostics final
{
public:
    /** Borrows loader interfaces for a single actor observation. */
    explicit FE1Diagnostics(IPluginSelf* self);

    /** Reports only exact matches from the existing FE1 actor filters. */
    void ObserveActor(SDK::AActor* actor);

    /** Retires cached class identities at world and plugin lifecycle boundaries. */
    static void ClearClassClassificationCache();

#ifdef _DEBUG
    /** Enables passive snapshots for catalog spawners observed by the existing actor callback. */
    static void InitializeOrdinarySpawnerObservation(IPluginSelf* self);

    /** Drops weak actor identities when the Debug diagnostic lifecycle ends. */
    static void ShutdownOrdinarySpawnerObservation(IPluginSelf* self);

    /** Samples retained catalog spawners without enumerating global UObject or Mass storage. */
    static void ObserveOrdinarySpawners(SDK::UWorld* world, float deltaSeconds);

    /** Records native custom game settings after experience and save restoration. */
    static void ObserveEffectiveEnemySettings(SDK::UWorld* world, const char* boundary);

#endif

private:
    /** Reports the exterior panel's properties without changing its interaction behavior. */
    /** @param panel Panel supplied by the actor lifecycle callback. */
    /** @param className Direct reflected class name of `panel`. */
    void ObserveAccessPanel(SDK::AActor* panel, const std::string& className);

    /** Resolves an actor's world through its native level relationship. */
    /** @param actor Live actor valid for the current callback. */
    /** @return Its OwningWorld reference, or null when unavailable. */
    SDK::UWorld* ResolveActorWorld(SDK::AActor* actor) const;

    /** Reports whether the supplied actor's world matches the live GWorld. */
    /** @param actor Live actor whose world is compared. */
    /** @param label Short actor role included in the log. */
    void ReportCurrentWorldMatch(SDK::AActor* actor, const char* label) const;

    /** Prints one supported reflected scalar or object property. */
    /** @param object Live supplied object containing the property. */
    /** @param propertyName Reflected field name to read. */
    /** @param label Concise output label. */
    void WritePropertyLine(void* object, const char* propertyName, const char* label) const;

    /** Resolves metadata only from the supplied object's class and superclass chain. */
    /** @param object Live supplied object whose class owns the metadata. */
    /** @param propertyName Reflected field name to locate. */
    /** @return Borrowed property metadata, or null if unavailable. */
    PluginPropertyHandle FindProperty(void* object, const char* propertyName) const;

    /** Reads one reflected UObject property directly from the supplied object. */
    /** @param object Live object containing the field. */
    /** @param propertyName Reflected object-property name. */
    /** @param value Receives the pointer; it is not retained. */
    /** @return True when the reflected object property was read. */
    bool ReadObject(void* object, const char* propertyName, void** value) const;

    /** Reads a referenced object's name during the same callback. */
    /** @param object Live object containing the reference property. */
    /** @param propertyName Reflected object-property name. */
    /** @return Referenced object's short name, or an empty string. */
    std::string ReadObjectName(void* object, const char* propertyName) const;

    /** Reads one enum property using its reflected storage width. */
    /** @param object Live object containing the enum field. */
    /** @param property Borrowed enum metadata returned by FindProperty. */
    /** @param value Receives the integer representation. */
    /** @return True when the storage width is supported. */
    bool ReadEnumProperty(void* object, PluginPropertyHandle property, int64_t* value) const;

#ifdef _DEBUG
    /** Copies a supported scalar property into the transition snapshot. */
    std::string ReadPropertyText(void* object, const char* propertyName) const;
#endif

    /** Writes one formatted observation line to ModLoader.log. */
    /** @param line Message text without the `Replay:` prefix. */
    static void WriteLine(const char* line);

    /** Formats one observation line and writes it through the plugin logger. */
    /** @param format printf-style message format. */
    static void Logf(const char* format, ...);

#ifdef _DEBUG
    /** Reads and logs one exact ordinary catalog spawner state snapshot. */
    static void ObserveOrdinarySpawner(SDK::AActor* actor, const char* boundary, bool force);

    /** Joins one authored GUID to its current native Mass owners and queued requests. */
    static std::string ReadMassSpawnerState(SDK::UWorld* world, const SDK::FGuid& guid);

    /** Formats a registered handler entry after native handle validation. */
    static std::string FormatSpawnerRegistrationState(SDK::UMassEnemyAiHandlerSubsystem* handler,
        void* manager, const SDK::FGuid& guid, const SDK::FMassEntityHandle& handle);

    /** Reports both native finished collections without changing either owner. */
    static std::string ReadSpawnerPersistentState(SDK::UWorld* world, const SDK::FGuid& guid);
    /** Copies queued request counts once without retaining native map storage. */
    static void RefreshPendingSpawnerRequests(SDK::UWorld* world);

    /** Logs each distinct spawner trigger discovery failure once per Debug observation lifecycle. */
    static void ReportSpawnerTriggerDiscoveryFailureIfChanged();

    /** Formats the copied native request count for one exact authored GUID. */
    static std::string ReadSpawnerRequestState(const SDK::FGuid& guid);

    /** Compares native GUID words without relying on SDK equality operators. */
    static bool SameGuid(const SDK::FGuid& first, const SDK::FGuid& second);

#endif

    IPluginSelf* _self;
};
}
