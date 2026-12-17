/** Declares bounded inspection of live worlds, levels and supplied actors. */
#pragma once

#include <string>

struct IPluginSelf;

namespace SDK
{
    class AActor;
    class ACrAISpawner;
    class ULevel;
    class UObject;
    class UWorld;
    class FName;
    class FWeakObjectPtr;
    struct FGuid;
}

namespace Replay
{
/** Reads borrowed native objects synchronously at their callers' existing lifecycle boundaries. */
class FacilityInspection final
{
public:
    /** Returns the current world through the loader's GWorld binding. */
    static SDK::UWorld* CurrentWorld(const IPluginSelf* self);

    /** Reads the borrowed level's outermost package identity. */
    static bool GetLevelCellPackageName(SDK::ULevel* level, std::string* packageName);

    /** Checks loaded membership before dereferencing the candidate level. */
    static bool IsLevelResidentInWorld(SDK::UWorld* world, SDK::ULevel* level);

    /** Checks resident and transition arrays against a caller's native package-name predicate.
     * @param world Current world whose bounded level arrays are inspected.
     * @param isRelevantCell Predicate receiving the outermost package FName by reference.
     * @return True only when no relevant cell is loaded or changing visibility.
     */
    static bool AreAuthoredCellsUnloaded(SDK::UWorld* world,
        bool (*isRelevantCell)(const SDK::FName& cellName));

    /** Matches one class name against the supplied actor's superclass chain. */
    static bool IsActorClass(const SDK::AActor* actor, const char* className);

    /** Captures a validated weak identity through one indexed UObject slot lookup. */
    static bool TryCaptureWeakIdentity(const SDK::UObject* object,
        SDK::FWeakObjectPtr* identity);

    /** Copies a specified reflected actor GUID only when its native shape matches. */
    static bool ReadActorGuid(IPluginSelf* self, SDK::AActor* actor,
        const char* propertyName, SDK::FGuid* guid);

    /** Copies the native spawner GUID and checks for the zero identity. */
    static bool ReadSpawnerGuid(const SDK::ACrAISpawner* spawner, SDK::FGuid* guid);

    /** Compares all four native words of a GUID. */
    static bool EqualGuid(const SDK::FGuid& left, const SDK::FGuid& right);
};
}
