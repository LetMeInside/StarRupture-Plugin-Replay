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
    class ACrMegamachineMainEngine;
    class UWorld;
}

namespace Replay
{
struct FacilityResetPlan;
struct CompletionPresentationPolicy;
struct FacilityRuntimeState;
struct RegenerationCooldownTicket;
enum class CompletionMessageClassification : std::uint8_t
{
    Unknown,
    FirstPlaythrough,
    SubsequentPlaythrough
};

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
    FacilityRuntimeState& (*RuntimeState)();
    void (*OnRegenerationCooldownAdmission)(const RegenerationCooldownTicket& ticket);
    bool (*MatchesCompletionStation)(const SDK::AActor* actor);
    CompletionMessageClassification (*OnLocalCompletionBeginning)(
        SDK::ACrMegamachineMainEngine* station);
    bool (*OnLocalCompletion)(SDK::ACrMegamachineMainEngine* station,
        CompletionMessageClassification classification, bool* replayRewardGranted);
    const FacilityResetPlan& (*ResetPlan)();
    bool (*RestrictKeycard)(const SDK::ACrMegamachineDoor* door);
#ifdef _DEBUG
    void (*ReportKeycardValidation)(SDK::ACrMegamachineDoor* door, bool restricted,
        bool originalCalled, bool originalResult);
    void (*ClearKeycardDiagnostics)();
#endif
#ifdef MODLOADER_CLIENT_BUILD
    const CompletionPresentationPolicy* Completion;
#endif
};
}
