/** Declares immutable authored views and the callbacks used by facility routing. */
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

struct IPluginSelf;

namespace SDK
{
    class AActor;
    class ACrMegamachineDoor;
    class UWorld;
}

namespace Replay
{
struct FacilityResetPlan;
struct CompletionPresentationPolicy;

/** Identifies one registered facility within this process. */
enum class FacilityId
{
    FE1
};

/** Describes one facility. Catalog views refer to static authored storage. */
struct FacilityDefinition
{
    FacilityId Id;
    std::span<const std::array<std::uint32_t, 4>> FinaleSpawnerGuids;
    bool (*IsFinaleCell)(const char* cell);
    bool (*IsOrdinaryCell)(std::string_view cell);
    bool (*TryReadPlayerMembership)(const SDK::AActor* pawn, bool& inside);
    void (*ObserveActor)(IPluginSelf* self, SDK::AActor* actor);
    void (*OnWorldEnding)(SDK::UWorld* world);
    void (*OnSaveLoaded)();
    void (*OnExperienceReady)();
#ifdef MODLOADER_CLIENT_BUILD
    const FacilityResetPlan& (*ResetPlan)();
    bool (*RestrictKeycard)(const SDK::ACrMegamachineDoor* door);
#ifdef _DEBUG
    void (*ReportKeycardValidation)(SDK::ACrMegamachineDoor* door, bool restricted,
        bool originalCalled, bool originalResult);
    void (*ClearKeycardDiagnostics)();
#endif
    const CompletionPresentationPolicy* Completion;
#endif
};
}
