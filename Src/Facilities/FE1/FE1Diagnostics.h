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
    class UWorld;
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

private:
    /** Reports station state at ModLoader's AActor::BeginPlay callback boundary. */
    /** @param station Known placed station supplied by the actor lifecycle callback. */
    /** @param className Direct reflected class name of `station`. */
    void ObserveStation(SDK::AActor* station, const std::string& className);

    /** Reports the exterior panel's properties without changing its interaction behavior. */
    /** @param panel Panel supplied by the actor lifecycle callback. */
    /** @param className Direct reflected class name of `panel`. */
    void ObserveAccessPanel(SDK::AActor* panel, const std::string& className);

    /** Reports a child timeline only when its live asset is one of the authored waves. */
    /** @param timeline Child timeline supplied by the actor lifecycle callback. */
    /** @param className Direct reflected class name of `timeline`. */
    void ObserveChildTimeline(SDK::AActor* timeline, const std::string& className);

    /** Reports direct member identities from one timeline-owned spawner array. */
    /** @param timeline Timeline whose reflected array is inspected synchronously. */
    /** @param propertyName RegisteredSpawners or ActiveSpawners. */
    /** @param label Short name used to group the output. */
    void ObserveSpawnerArray(SDK::AActor* timeline, const char* propertyName, const char* label);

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

    /** Writes one formatted observation line to ModLoader.log. */
    /** @param line Message text without the `Replay:` prefix. */
    static void WriteLine(const char* line);

    /** Formats one observation line and writes it through the plugin logger. */
    /** @param format printf-style message format. */
    static void Logf(const char* format, ...);

    IPluginSelf* _self;
};
}
