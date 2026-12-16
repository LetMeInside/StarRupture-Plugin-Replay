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
    class UCrFlowEventBase;
    class UWorld;
}

namespace Replay
{
struct FacilityResetPlan;
struct CompletionPresentationPolicy;
/** Supplies one facility's common native flow name and exact authored popup matcher. */
struct CompletionFlowPolicy
{
    const wchar_t* FlowName;
    bool (*MatchesPopup)(const SDK::UCrFlowEventBase* event);
};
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

/** Defines one aligned map-space rectangle in a facility recovery region. */
struct PlayerRecoveryRegion
{
    double MinimumU;
    double MinimumV;
    double MaximumU;
    double MaximumV;
};

/** Provides one facility's immutable recovery region, native door and destination. */
struct PlayerRecoveryDefinition
{
    std::span<const PlayerRecoveryRegion> Regions;
    double AlignedOriginX;
    double AlignedOriginY;
    double AlignedUAxisX;
    double AlignedUAxisY;
    double AlignedVAxisX;
    double AlignedVAxisY;
    double MinimumRootZ;
    double MaximumRootZ;
    double DestinationX;
    double DestinationY;
    double DestinationZ;
    std::array<std::uint32_t, 4> ExitDoorGuid;
    std::string_view ExitDoorCell;
    std::string_view DestinationCell;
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
        CompletionMessageClassification classification);
    const CompletionFlowPolicy* CompletionFlow;
    const FacilityResetPlan& (*ResetPlan)();
    bool (*RestrictKeycard)(const SDK::ACrMegamachineDoor* door);
    std::span<const PlayerRecoveryDefinition> PlayerRecoveries;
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
