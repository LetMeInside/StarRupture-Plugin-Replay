/** Resolves Replay's existing version-map, fingerprint and native field contracts. */
#include "Fingerprints.h"
#include "NativeApi.h"
#include "plugin.h"
#include "plugin_helpers.h"
#include "plugin_map.h"

#include <iterator>
#include <string_view>
#include <type_traits>
#include <utility>

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "AuItems_classes.hpp"
#include "Chimera_classes.hpp"
#include "ChimeraMassCommon_classes.hpp"
#include "Chimera_parameters.hpp"
#include "Chimera_structs.hpp"
#include "AuActorPlacement_classes.hpp"
#include "MassAIPrototypeEnemyRuntime_classes.hpp"
#include "Engine_parameters.hpp"
#include "CoreUObject_classes.hpp"
#include "MassActors_structs.hpp"
#include "MassEntity_structs.hpp"
#include "MassAIPrototypeEnemyRuntime_structs.hpp"
#include "BP_Foundable_Base_parameters.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#include <cstddef>
#include <limits>

namespace Replay
{
namespace
{
    using CrAISpawnRequestMap = SDK::TMap<SDK::FCrAISpawnRequestHandle, SDK::FCrAISpawnRequestData>;

    using OwnershipMap = SDK::TMap<SDK::FCrMassPersistentEntityID, SDK::FCrFoundableEntitySpawnData>;
    using ExecutedSet = SDK::TSet<SDK::FGuid>;

    PluginFieldCandidate g_liveFinishedSpawnerGuidRows[]{
        { 130045, 0x90, 0x50, 0, nullptr },
        { 131596, 0x90, 0x50, 0, nullptr }
    };
    PluginFieldCandidate g_massEntityManagerRows[]{
        { 130045, 0x38, 0x10, 0, nullptr },
        { 131596, 0x38, 0x10, 0, nullptr }
    };
    PluginFieldCandidate g_spawnRequestsRows[]{
        { 130045, 0x30, sizeof(CrAISpawnRequestMap), 0, nullptr },
        { 131596, 0x30, 0x50, 0, nullptr }
    };
    // Shared-map rows resolve first; retain the embedded CL fallback for offline loader use.
    PluginFieldCandidate g_liveDoorWasOpenedRows[]{
        { 131596, 0x32A, sizeof(bool), 0xFF, nullptr }
    };
    // PDB-qualified CL-131596 metadata fallbacks for the supported native-field resolver.
    // A loader row for that changelist is cross-checked; newer changelists need loader rows.
    PluginFieldCandidate g_levelActorsMetadataRows[]{ { 131596, 0xA0, 0x10, 0, nullptr } };
    PluginFieldCandidate g_childPropertiesMetadataRows[]{ { 131596, 0x50, 0x08, 0, nullptr } };
    PluginFieldCandidate g_functionFlagsMetadataRows[]{ { 131596, 0xB0, 0x04, 0, nullptr } };
    PluginFieldCandidate g_parmsSizeMetadataRows[]{ { 131596, 0xB6, 0x02, 0, nullptr } };
    constexpr std::int32_t Build130045 = 130045;
    constexpr std::int32_t EntityRegistrationsCandidateOffset = 0x90;
    constexpr std::int32_t ExecutedSpawnerGuidsCandidateOffset = 0x1D0;
    auto g_foundableVisibilitySize = SR_PARAMS_SIZE(
        BP_Foundable_Base_C, UpdateFoundableVisibilityForStorageState);
    auto g_foundableVisibilityInput = SR_PARAM(
        BP_Foundable_Base_C, UpdateFoundableVisibilityForStorageState, BeginPlay);
    PluginMap::Feature g_foundableVisibilityFeature{
        "foundable-visibility-refresh", "Foundable visibility refresh",
        PluginMap::KeysOf(g_foundableVisibilitySize, g_foundableVisibilityInput), {}};
    // The SDK permits this scanner's late-field ResolveField call after OnPluginLoadHooks;
    // IPluginSelf is passed by the invoking feature and is not retained.
    IPluginHookScanner* g_lateFieldScanner = nullptr;

    // Build-qualified scan candidates; runtime addresses always come from the loader.
#ifdef MODLOADER_CLIENT_BUILD
    constexpr std::uint32_t CandidateImageStamp = 0x6DEEC2A7;
    constexpr std::uint32_t CandidateImageSize = 0x0F52E000;
    constexpr char MassEnemySpawnSubsystemLocator[] =
        "E8 ?? ?? ?? ?? 48 8B CE 48 89 44 24 68";
    constexpr char StorageContainerStaticStructLocator[] =
        "48 83 EC 28 48 8B 05 0D AD 4A 07 48 85 C0";
#else
    constexpr std::uint32_t CandidateImageStamp = 0x9434BD40;
    constexpr std::uint32_t CandidateImageSize = 0x0E46E000;
    constexpr char MassEnemySpawnSubsystemLocator[] =
        "E8 ?? ?? ?? ?? 49 8B CE 48 89 45 C0";
    constexpr char StorageContainerStaticStructLocator[] =
        "48 83 EC 28 48 8B 05 CD 94 BE 06 48 85 C0";
#endif

    constexpr char FoundableFragmentLocator[] =
        "E8 ?? ?? ?? ?? 4C 8B C0 48 8B D3 48 8B CF E8 ?? ?? ?? ?? 41 0F 10 87 D4 02 00 00";
    constexpr char EnemySpawnerFragmentLocator[] =
        "E8 ?? ?? ?? ?? 4C 8B C0 48 8D 53 38";
    constexpr char ItemDataBaseSubsystemLocator[] =
        "E8 ?? ?? ?? ?? 48 8B D7 48 8B C8 E8 ?? ?? ?? ?? 48 83 C3 20";
    constexpr char AiSpawnRequestSubsystemLocator[] =
        "E8 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 8B 97 90 02 00 00";
    constexpr char PersistentIdSubsystemLocator[] =
        "E8 ?? ?? ?? ?? 0F 10 03 48 8B 6C 24 30";
    constexpr char MassSaveSubsystemLocator[] =
        "E8 ?? ?? ?? ?? 48 89 45 A0 48 85 FF";
    constexpr char EnemyAiHandlerSubsystemLocator[] =
        "E8 ?? ?? ?? ?? 48 8B F8 48 8B CB 48 85 C0 74 ?? E8 ?? ?? ?? ??";
    constexpr char InventoryFragmentLocator[] =
        "E8 ?? ?? ?? ?? 48 8B D0 48 8D 4D F8 E8 ?? ?? ?? ?? 4C 8B E8";
    constexpr char WeakObjectValidLocator[] =
        "A9 00 00 20 10 75 ?? 48 8B 5C 24 50";
    constexpr char ExecutedGuidRemoveLocator[] =
        "8B 3F 0F 1F 00 48 63 C2 48 8D 0C 40";
    constexpr char FastArrayDirtyLocator[] =
        "48 89 5C 24 08 57 48 83 EC 30 8B 41 08 33 FF 48 8B D9 3B 41 34 74 ?? E8 ?? ?? ?? ?? 8B 43 0C 48 8D 4B 0C 89 7B 08 85 C0 79 ?? 48 89 4C 24 28 8D 57 04 8D 4F 10 89 7C 24 20 4C 8B CB 45 33 C0 E8 ?? ?? ?? ?? C7 43 30 FF FF FF FF 89 7B 34 89 7B 28 8B 43 54 FF C0 48 C7 83 F8 00 00 00 FF FF FF";
    constexpr char FindTimerLocator[] =
        "48 89 5C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8B F2 48 8B F9 E8 ?? ?? ?? ?? 84 C0 75 ?? 4C 8D";
    constexpr char ClearTimerLocator[] =
        "48 89 5C 24 08 48 89 54 24 10 57 48 83 EC 20 48 8B DA 48 8B F9 E8 ?? ?? ?? ?? 84 C0 75 ?? 4C 8D";
    constexpr char ActiveAiCountPattern[] =
        "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 48 8B DA 48 8B F1 48 8B CB BA 10 00 00 00 E8 ?? ?? ?? ?? 4C 8B C3 48 8D 4E 30 8B D0 E8 ?? ?? ?? ?? 83 F8 FF 75 ?? 48 8D 05 ?? ?? ?? ?? 41 B9 A9 00 00";
    constexpr std::pair<std::string_view, PluginScanCandidate> HotfixBuild131596Locators[]{
#ifdef MODLOADER_CLIENT_BUILD
        { "UCrRadiationBordersSubsystem::SetRadiationLevel",
            { 131596, CandidateImageStamp, CandidateImageSize, nullptr, 0, 0, -1, 0x07873C80 } },
#else
        { "UCrRadiationBordersSubsystem::SetRadiationLevel",
            { 131596, CandidateImageStamp, CandidateImageSize, nullptr, 0, 0, -1, 0x07117F80 } },
#endif
        { "UMassEnemyAiHandlerSubsystem::GetActiveAiCount",
            { 131596, CandidateImageStamp, CandidateImageSize, ActiveAiCountPattern,
                0, 0, -1, 0 } },
        { "FMassEnemySpawnerFragment::StaticStruct",
            { 131596, CandidateImageStamp, CandidateImageSize, EnemySpawnerFragmentLocator,
                PLUGIN_SCAN_FLAG_FOLLOW_REL32, 0, 0, 0 } },
        { "UWorld::GetSubsystem<UMassEnemySpawnSubsystem>",
            { 131596, CandidateImageStamp, CandidateImageSize, MassEnemySpawnSubsystemLocator,
                PLUGIN_SCAN_FLAG_FOLLOW_REL32, 0, 0, 0 } },
#ifdef _DEBUG
        { "FTimerManager::FindTimer",
            { 131596, CandidateImageStamp, CandidateImageSize, FindTimerLocator,
                0, 0, -1, 0 } },
        { "FTimerManager::InternalClearTimer",
            { 131596, CandidateImageStamp, CandidateImageSize, ClearTimerLocator,
                0, 0, -1, 0 } },
#endif
        { "UWorld::GetSubsystem<UCrMassSaveSubsystem>",
            { 131596, CandidateImageStamp, CandidateImageSize, MassSaveSubsystemLocator,
                PLUGIN_SCAN_FLAG_FOLLOW_REL32, 0, 0, 0 } },
        { "UWorld::GetSubsystem<UCrMassPersistentIDSubsystem>",
            { 131596, CandidateImageStamp, CandidateImageSize, PersistentIdSubsystemLocator,
                PLUGIN_SCAN_FLAG_FOLLOW_REL32, 0, 0, 0 } },
        { "FCrMassFoundableFragment::StaticStruct",
            { 131596, CandidateImageStamp, CandidateImageSize, FoundableFragmentLocator,
                PLUGIN_SCAN_FLAG_FOLLOW_REL32, 0, 0, 0 } },
        { "FWeakObjectPtr::IsValid",
            { 131596, CandidateImageStamp, CandidateImageSize, WeakObjectValidLocator,
                0, -372, -1, 0 } },
        { "FCrItemsStorageContainer::StaticStruct",
            { 131596, CandidateImageStamp, CandidateImageSize, StorageContainerStaticStructLocator,
                0, 0, -1, 0 } },
        { "FFastArraySerializer::MarkArrayDirty",
            { 131596, CandidateImageStamp, CandidateImageSize, FastArrayDirtyLocator,
                0, 0, -1, 0 } },
        { "UWorld::GetSubsystem<UAuItemDataBaseSubsystem>",
            { 131596, CandidateImageStamp, CandidateImageSize, ItemDataBaseSubsystemLocator,
                PLUGIN_SCAN_FLAG_FOLLOW_REL32, 0, 0, 0 } },
        { "TSet<FGuid,DefaultKeyFuncs<FGuid,0>,FDefaultSetAllocator>::Remove",
            { 131596, CandidateImageStamp, CandidateImageSize, ExecutedGuidRemoveLocator,
                0, -107, -1, 0 } },
        { "UWorld::GetSubsystem<UCrAISpawnRequestSubsystem>",
            { 131596, CandidateImageStamp, CandidateImageSize, AiSpawnRequestSubsystemLocator,
                PLUGIN_SCAN_FLAG_FOLLOW_REL32, 0, 0, 0 } },
        { "FCrInventoryFragment::StaticStruct",
            { 131596, CandidateImageStamp, CandidateImageSize, InventoryFragmentLocator,
                PLUGIN_SCAN_FLAG_FOLLOW_REL32, 0, 0, 0 } },
    };

    constexpr char MainEngineCompletedPattern[] =
        "48 81 EC 88 00 00 00 48 89 9C 24 98 00 00 00 48 8B D9";
#ifdef _DEBUG
    constexpr char TimelineEventOnPlayPattern[] =
        "80 B9 76 03 00 00 00 BA 04 00 00 00 B8 01 00 00 00 0F 44 D0 E9 ?? ?? ?? ??";
    constexpr char TimelineEventOnCompletedPattern[] =
        "40 53 48 83 EC 20 80 B9 76 03 00 00 00 48 8B D9 74 11 48 81 C1 20 04 00 00 E8 ?? ?? ?? ?? 48 85 C0 75 0F B2 03 48 8B CB 48 83 C4 20 5B E9 ?? ?? ?? ??";
#endif
    constexpr char FlowExecutePattern[] =
        "48 8B C4 55 56 41 57 48 8D 68 A1 48 81 EC 90 00 00 00 80 B9 AC 00 00 00 00";
    constexpr char FlowDeactivatePattern[] =
        "48 8B C4 48 89 58 08 48 89 70 10 57 48 83 EC 60 33 F6 48 8D 99 80 00 00 00";
    constexpr char PopupExecutePattern[] =
        "40 56 57 48 81 EC 98 00 00 00 48 83 79 40 00 48 8B F2 48 8B F9";
    constexpr char WaitFlowEventExecutePattern[] =
        "48 89 5C 24 18 55 56 57 48 8D 6C 24 B9 48 81 EC C0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 37 80 3D ?? ?? ?? ?? 00 48 8B FA 48 8B D9 74 ?? 48 85 D2 74 ?? 48 8B CA E8 ?? ?? ?? ?? 48 89 7B 50";
    constexpr char ShowInfoPopupWindowPattern[] =
        "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 E9 48 81 EC D8 00 00 00 48 8B 75 7F";
    constexpr char TextureCreateTransientPattern[] =
        "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 A0 48 81 EC 60 01 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 50 4C 8B AD C0 00 00 00 44 8B E1 41 0F B6 C0 44 8B FA 88 44 24 50 49 8B D9";
    constexpr char UObjectReleaseRefPattern[] =
        "80 3D ?? ?? ?? ?? 00 0F 84 ?? ?? ?? ?? C3 CC CC 40 53 55 56 57 41 54 41 56 41 57 48 83 EC 50 48 8B EA 4C 8B F9 48 8B D1 49 8B D8 48 8D 4C 24 30 E8 ?? ?? ?? ?? 4D 8B 67 08 49 8D 77 08 4D 63 77 10 49 8B FC 49 C1 E6 04 4D 03 F4 4D 3B E6 74 ?? 33 C0 88 84 24 90 00 00 00 48 39 5F 08 75 ?? 88 84 24 98 00 00 00 48 85 ED 74 ?? 48 8B CF 88 84 24 A0 00 00 00 E8 ?? ?? ?? ?? 48 3B E8 74 ?? 48 83 C7 10 49 3B FE 75 ?? 49 8D 77 08 41 B0 01 48 8D 94 24 A8 00 00 00 48 8B CE E8 ?? ?? ?? ?? 48 8D 4C 24 30 E8 ?? ?? ?? ?? 48 83 C4 50 41 5F 41 5E 41 5C 5F 5E 5D 5B C3 49 2B FC 49 8D 77 08 48 C1 FF 04 83 FF FF 74 ?? 48 63 56 08 48 8D 5E 08 33 C0 8B CF F7 D1 48 8B EE C1 E9 1F 3B FA 0F 4C C1 85 C0 75 ?? 48 89 54 24 28 4C 8D 0D ?? ?? ?? ?? 48 63 CF 48 8D 15 ?? ?? ?? ?? 48 89 4C 24 20 41 B8 2B 04 00 00 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 49 8D 6F 08 8B 0B BA 01 00 00 00 4C 8B 0E 8B C1 2B C7 FF C8 3B C2 0F 4F C2 85 C0 74 ?? 2B C8 4C 63 C0 48 63 D1 48 C1 E2 04 48 63 CF 49 03 D1 48 C1 E1 04 49 03 C9 49 C1 E0 04 E8 ?? ?? ?? ?? 48 8B F5 FF 0B E9 ?? ?? ?? ?? CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC 48 89 5C 24 18 55 48 83 EC 20 8B 41 08 48 8B EA 48 8B D9 3B 41 34 0F 84 ?? ?? ?? ?? 4C 8B C2 48 89 74 24 30 49 C1 E8 04 41 8B C0 48 89 7C 24 38 C1 E8 10 33 FF 41 33 C0 4C 8B 43 40 69 D0 6B CA EB 85 8B C2 C1 E8 0D 33 C2 69 C8 35 AE B2 C2 48 63 C1 8B D1 48 C1 EA 10 48 33 D0 8B 43 48 FF C8 48 63 C8 48 8D 43 38 48 23 D1 4D 85 C0 4C 0F 44 C0 41 8B 04 90 49 8D 34 90 83 F8 FF 74 ?? 66 90 48 63 C8 48 8D 14 89 48 8B 0B 48 39 2C D1 4C 8D 04 D1";
}

void Fingerprints::Resolve(IPluginSelf* self, IPluginHookScanner* scanner, ResolvedAddresses& addresses)
{
    addresses = {};
    g_lateFieldScanner = nullptr;
    g_foundableVisibilityFeature.on = false;
    if (self == nullptr || scanner == nullptr)
    {
        return;
    }
    g_lateFieldScanner = scanner;

    const bool mappedContractsReady = ResolveMappedContracts(self, scanner, addresses);
    const bool requiredFunctionsReady = ResolveRequired(self, scanner, addresses);
#ifdef _DEBUG
    const bool debugSpawnerFragmentFieldsReady = ResolveDebugSpawnerFragmentFields(self, scanner, addresses);
    if (!debugSpawnerFragmentFieldsReady)
    {
        LOG_WARN("Replay: Debug Mass spawner fragment field observations incomplete, mapped fields did not resolve");
    }
#endif
    const bool mainEngineCompletedReady = BindAddress(scanner, self, addresses.MainEngineCompleted,
        "ACrMegamachineMainEngine::OnCompleted", MainEngineCompletedPattern);
    const bool flowExecuteReady = BindAddress(scanner, self, addresses.FlowExecute,
        "UCrFlowSubsystem::ExecuteFlow", FlowExecutePattern);
    const bool flowDeactivateReady = BindAddress(scanner, self, addresses.FlowDeactivate,
        "UCrFlowSubsystem::Deactivate", FlowDeactivatePattern);
    const bool waitFlowExecuteReady = BindAddress(scanner, self, addresses.WaitFlowEventExecute,
        "UCrWaitFlowEvent::Execute", WaitFlowEventExecutePattern);
    const bool sharedFlowReady = flowExecuteReady && flowDeactivateReady && waitFlowExecuteReady;

    bool presentationReady = true;
#ifdef MODLOADER_CLIENT_BUILD
    presentationReady = ResolvePresentation(self, scanner, addresses);
#endif
    addresses.RequiredReady = mappedContractsReady && requiredFunctionsReady
        && mainEngineCompletedReady && sharedFlowReady && presentationReady;
    if (!mappedContractsReady) ReportResolutionFailure(self, "mapped fields or ABI");
    if (!requiredFunctionsReady) ReportResolutionFailure(self, "required functions");
    if (!mainEngineCompletedReady) ReportResolutionFailure(self, "ACrMegamachineMainEngine::OnCompleted");
    if (!flowExecuteReady) ReportResolutionFailure(self, "UCrFlowSubsystem::ExecuteFlow");
    if (!flowDeactivateReady) ReportResolutionFailure(self, "UCrFlowSubsystem::Deactivate");
    if (!waitFlowExecuteReady) ReportResolutionFailure(self, "UCrWaitFlowEvent::Execute");
    if (!presentationReady) ReportResolutionFailure(self, "Client presentation bindings");
}

bool Fingerprints::ResolveMappedContracts(IPluginSelf* self,
    IPluginHookScanner* scanner, ResolvedAddresses& addresses)
{
    if (self == nullptr || scanner == nullptr)
    {
        return false;
    }
    const bool worldFieldsResolved = ResolveMappedWorldContracts(self, scanner, addresses);
    const bool subsystemLookupFieldsResolved =
        ResolveMappedSubsystemLookupFields(self, scanner, addresses);
    const bool facilityFieldsResolved = ResolveMappedFacilityContracts(self, scanner, addresses);
    const bool inventoryFieldsResolved = ResolveMappedInventoryContracts(self, scanner, addresses);
    const bool parameterContractsResolved = VerifyNativeParameterLayouts(self, scanner, addresses);
    const bool aggregateContractsResolved = VerifyNativeAggregateLayouts(self, scanner);
    const bool massAdmissionFieldsResolved = ResolveMassAdmissionFields(self, scanner, addresses);
    const bool pendingRequestFieldResolved = ResolvePendingRequestField(self, scanner, addresses);
    const bool ordinarySpawnerFieldsResolved = ResolveOrdinarySpawnerFields(self, scanner, addresses);
    const bool liveDoorFieldResolved = ResolveLiveDoorField(self, scanner, addresses);
    const bool foundableFieldResolved = ResolveFoundableField(self, scanner, addresses);
    const bool massSpawnerFieldsResolved = ResolveMassSpawnerFields(self, scanner, addresses);
    const bool mappedLayoutsValid = NativeApi::ValidateMappedFields(addresses, self);
    if (!worldFieldsResolved) ReportResolutionFailure(self, "world field mappings");
    if (!subsystemLookupFieldsResolved)
    {
        ReportResolutionFailure(self, "SubsystemBlueprintLibrary.GetWorldSubsystem parameters");
    }
    if (!facilityFieldsResolved) ReportResolutionFailure(self, "facility field mappings");
    if (!inventoryFieldsResolved) ReportResolutionFailure(self, "inventory field mappings");
    if (!parameterContractsResolved) ReportResolutionFailure(self, "native parameter mapping or ABI");
    if (!aggregateContractsResolved) ReportResolutionFailure(self, "native aggregate size or ABI");
    if (!massAdmissionFieldsResolved) ReportResolutionFailure(self, "Mass admission field mappings");
    if (!pendingRequestFieldResolved) ReportResolutionFailure(self, "pending request field mapping");
    if (!ordinarySpawnerFieldsResolved) ReportResolutionFailure(self, "ordinary spawner field mappings");
    if (!liveDoorFieldResolved) ReportResolutionFailure(self, "ACrMegamachineDoor::bWasOpened");
    if (!foundableFieldResolved) ReportResolutionFailure(self, "foundable ownership field mapping");
    if (!massSpawnerFieldsResolved) ReportResolutionFailure(self, "Mass spawner field mappings");
    if (!mappedLayoutsValid) ReportResolutionFailure(self, "mapped field ABI validation");
    return worldFieldsResolved && facilityFieldsResolved && inventoryFieldsResolved
        && parameterContractsResolved && aggregateContractsResolved
        && subsystemLookupFieldsResolved
        && massAdmissionFieldsResolved && pendingRequestFieldResolved
        && ordinarySpawnerFieldsResolved && liveDoorFieldResolved
        && foundableFieldResolved && massSpawnerFieldsResolved && mappedLayoutsValid;
}

bool Fingerprints::ResolveFoundableVisibilityParameters(IPluginSelf* self,
    PluginFieldSpec& size, PluginFieldSpec& input)
{
    if (self == nullptr || g_lateFieldScanner == nullptr)
    {
        return false;
    }
    if (!PluginMap::ResolveLateFields(g_lateFieldScanner, self,
        g_foundableVisibilitySize, g_foundableVisibilityInput))
    {
        return false;
    }
    g_foundableVisibilityFeature.on = true;
    static_cast<PluginFieldSpec&>(size) = g_foundableVisibilitySize;
    static_cast<PluginFieldSpec&>(input) = g_foundableVisibilityInput;
    return true;
}

void Fingerprints::RetireLateFields() noexcept
{
    g_lateFieldScanner = nullptr;
    g_foundableVisibilityFeature.on = false;
    g_foundableVisibilitySize.offset = -1;
    g_foundableVisibilitySize.resolvedSize = 0;
    g_foundableVisibilityInput.offset = -1;
    g_foundableVisibilityInput.resolvedSize = 0;
}

void Fingerprints::ReportResolutionFailure(IPluginSelf* self, const char* contract)
{
    if (self && self->logger)
    {
        self->logger->Error(self, "Replay: required native contract group rejected name = %s", contract);
    }
}

void Fingerprints::ReportUnresolvedFields(IPluginSelf* self,
    const PluginFieldSpec* const* fields, std::size_t count)
{
    if (self == nullptr || self->logger == nullptr || fields == nullptr)
    {
        return;
    }
    for (std::size_t index = 0; index < count; ++index)
    {
        const auto& field = *fields[index];
        if (!PluginMap::IsResolved(field))
        {
            self->logger->Error(self,
                "Replay: required mapped field unresolved key = %s, flags = 0x%X, expectedSize = %u, builtOffset = %d, actualOffset = %d, actualSize = %u",
                field.key, field.flags, field.size, field.builtOffset, field.offset,
                field.resolvedSize);
        }
    }
}

std::uintptr_t Fingerprints::ResolveNativeAddress(IPluginHookScanner* scanner,
    IPluginSelf* self, const char* key, const char* pattern, int kind,
    std::int32_t followRel32At, std::int32_t resultOffset)
{
    if (scanner == nullptr || self == nullptr || key == nullptr)
    {
        return 0;
    }

    PluginScanRequest request = PLUGIN_SCAN_REQUEST_INIT;
    request.hookName = key;
    request.pattern = pattern;
    request.kind = kind;
    request.resultOffset = resultOffset;
    request.flags = PLUGIN_SCAN_FLAG_MAP_KEY;
    if (followRel32At >= 0)
    {
        request.flags |= PLUGIN_SCAN_FLAG_FOLLOW_REL32;
        request.followRel32At = followRel32At;
    }

    for (const auto& [locatorKey, locator] : HotfixBuild131596Locators)
    {
        if (locatorKey == key)
        {
            request.candidates = &locator;
            request.candidateCount = 1;
            break;
        }
    }

    const auto address = scanner->Resolve(self, &request);
    if (address == 0 && self->logger)
    {
        self->logger->Error(self,
            "Replay: required native function resolution failed key = %s, kind = %d, resultOffset = %d, rel32 = %d",
            key, kind, resultOffset, followRel32At);
    }
    return address;
}

bool Fingerprints::ResolveNativeField(IPluginHookScanner* scanner,
    IPluginSelf* self, const char* key, const char* className, const char* member,
    std::uint32_t flags, std::uint32_t size, std::int32_t builtOffset,
    const PluginFieldCandidate* candidates, std::uint32_t candidateCount,
    std::int32_t* offset, std::uint32_t* resolvedSize)
{
    if (scanner == nullptr || self == nullptr || key == nullptr || className == nullptr
        || offset == nullptr || resolvedSize == nullptr)
    {
        return false;
    }

    PluginFieldSpec field{ key, className, member, flags, size, builtOffset };
    const bool fieldResolved = candidates == nullptr
        ? PluginMap::ResolveFields(scanner, self, field)
        : PluginMap::ResolveField(scanner, self, field, candidates, candidateCount);
    if (!fieldResolved)
    {
        if (self->logger)
        {
            self->logger->Error(self,
                "Replay: required native field resolution failed key = %s, flags = 0x%X, expectedSize = %u, builtOffset = %d, candidateCount = %u",
                key, flags, size, builtOffset, candidateCount);
        }
        return false;
    }

    *offset = field.offset;
    *resolvedSize = field.resolvedSize;
    return true;
}

bool Fingerprints::BindExactField(IPluginHookScanner* scanner, IPluginSelf* self, const char* key, const char* type,
    const char* member, std::int32_t expectedOffset, std::uint32_t size,
    const PluginFieldCandidate* candidates, std::uint32_t candidateCount, ResolvedNativeField& field)
{
    ResolvedNativeField result{};
    const bool fieldResolved = ResolveNativeField(scanner, self, key, type, member,
        PLUGIN_FIELD_NATIVE, size, expectedOffset, candidates, candidateCount,
        &result.Offset, &result.Size);
    if (!fieldResolved || result.Size != size)
    {
        if (self && self->logger)
        {
            self->logger->Error(self,
                "Replay: native field contract rejected key = %s, resolved = %s, offset = %d, expectedOffset = %d, actualSize = %u, expectedSize = %u",
                key, fieldResolved ? "yes" : "no", result.Offset, expectedOffset,
                result.Size, size);
        }
        return false;
    }
    field = result;
    return true;
}

bool Fingerprints::VerifyNativeAggregateLayouts(IPluginSelf* self, IPluginHookScanner* scanner)
{
    static_assert(sizeof(SDK::FAuItemId) <= (std::numeric_limits<std::uint32_t>::max)());
    static_assert(sizeof(SDK::FAuSimpleItem) <= (std::numeric_limits<std::uint32_t>::max)());
    static_assert(sizeof(SDK::FCrStorageItem) <= (std::numeric_limits<std::uint32_t>::max)());
    static_assert(sizeof(SDK::FCrItemsStorageContainer) <= (std::numeric_limits<std::uint32_t>::max)());
    static_assert(sizeof(SDK::FInfectionActorSaveData) <= (std::numeric_limits<std::uint32_t>::max)());
    static_assert(sizeof(SDK::FCrAISpawnRequestData) <= (std::numeric_limits<std::uint32_t>::max)());
    static_assert(sizeof(SDK::FCrAISpawnRequestHandle) <= (std::numeric_limits<std::uint32_t>::max)());
    static_assert(sizeof(SDK::FCrMassPersistentEntityID) <= (std::numeric_limits<std::uint32_t>::max)());
    static_assert(sizeof(SDK::FCrEntitySpawnData) <= (std::numeric_limits<std::uint32_t>::max)());
    static_assert(sizeof(SDK::FCrFoundableEntitySpawnData) <= (std::numeric_limits<std::uint32_t>::max)());
    static_assert(sizeof(SDK::FMegamachineDoorSaveData) <= (std::numeric_limits<std::uint32_t>::max)());
    static_assert(sizeof(SDK::FMegamachineTimelineDeviceSaveData) <= (std::numeric_limits<std::uint32_t>::max)());
    static_assert(0x120 <= (std::numeric_limits<std::uint32_t>::max)());

    auto sizeFAuItemId = SR_SIZE_CHECK(FAuItemId);
    auto sizeFAuSimpleItem = SR_SIZE_CHECK(FAuSimpleItem);
    auto sizeFCrStorageItem = SR_SIZE_CHECK(FCrStorageItem);
    auto sizeFCrItemsStorageContainer = SR_SIZE_CHECK(FCrItemsStorageContainer);
    auto sizeFInfectionActorSaveData = SR_SIZE_CHECK(FInfectionActorSaveData);
    auto sizeFCrAISpawnRequestData = SR_SIZE_CHECK(FCrAISpawnRequestData);
    auto sizeFCrAISpawnRequestHandle = SR_SIZE_CHECK(FCrAISpawnRequestHandle);
    auto sizeFCrMassPersistentEntityID = SR_SIZE_CHECK(FCrMassPersistentEntityID);
    auto sizeFCrEntitySpawnData = SR_SIZE_CHECK(FCrEntitySpawnData);
    auto sizeFCrFoundableEntitySpawnData = SR_SIZE_CHECK(FCrFoundableEntitySpawnData);
    auto sizeFMegamachineDoorSaveData = SR_SIZE_CHECK(FMegamachineDoorSaveData);
    auto sizeFMegamachineTimelineDeviceSaveData = SR_SIZE_CHECK(FMegamachineTimelineDeviceSaveData);
    const bool layoutsResolved = PluginMap::ResolveFields(scanner, self, sizeFAuItemId, sizeFAuSimpleItem,
        sizeFCrStorageItem, sizeFCrItemsStorageContainer, sizeFInfectionActorSaveData,
        sizeFCrAISpawnRequestData, sizeFCrAISpawnRequestHandle, sizeFCrMassPersistentEntityID,
        sizeFCrEntitySpawnData, sizeFCrFoundableEntitySpawnData, sizeFMegamachineDoorSaveData,
        sizeFMegamachineTimelineDeviceSaveData);
    if (!layoutsResolved)
    {
        const PluginFieldSpec* fields[]{
            &sizeFAuItemId, &sizeFAuSimpleItem, &sizeFCrStorageItem,
            &sizeFCrItemsStorageContainer, &sizeFInfectionActorSaveData,
            &sizeFCrAISpawnRequestData, &sizeFCrAISpawnRequestHandle,
            &sizeFCrMassPersistentEntityID, &sizeFCrEntitySpawnData,
            &sizeFCrFoundableEntitySpawnData, &sizeFMegamachineDoorSaveData,
            &sizeFMegamachineTimelineDeviceSaveData
        };
        ReportUnresolvedFields(self, fields, std::size(fields));
    }
    return layoutsResolved;
}

bool Fingerprints::VerifyCompiledFields(IPluginSelf* self, IPluginHookScanner* scanner,
    const CompiledFieldContract* contracts, std::size_t count)
{
    bool allFieldsResolved = true;
    for (std::size_t index = 0; index < count; ++index)
    {
        const auto& contract = contracts[index];
        const PluginFieldCandidate nativeCandidates[]{
            {130045, contract.Offset, contract.Size, 0, nullptr},
            {131596, contract.Offset, contract.Size, 0, nullptr}
        };
        const auto* candidates = contract.Native ? nativeCandidates : nullptr;
        const auto candidateCount = contract.Native
            ? static_cast<std::uint32_t>(std::size(nativeCandidates)) : 0U;
        const auto flags = PLUGIN_FIELD_CHECK | (contract.Native ? PLUGIN_FIELD_NATIVE : 0U);
        std::int32_t offset = -1;
        std::uint32_t size = 0;
        allFieldsResolved = ResolveNativeField(scanner, self, contract.Key, contract.Type,
            contract.Member, flags, contract.Size, contract.Offset, candidates,
            candidateCount, &offset, &size) && allFieldsResolved;
    }
    return allFieldsResolved;
}

bool Fingerprints::ResolveMappedWorldContracts(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    auto worldGameState = SR_FIELD(decltype(SDK::UWorld::GameState), UWorld, GameState, 0);
    auto worldAuthorityGameMode = SR_FIELD(
        decltype(SDK::UWorld::AuthorityGameMode), UWorld, AuthorityGameMode, 0);
    auto worldLevels = SR_FIELD(decltype(SDK::UWorld::Levels), UWorld, Levels, 0);
    auto worldMakingVisibleLevels = SR_FIELD(
        decltype(SDK::UWorld::MakingVisibleLevels), UWorld, MakingVisibleLevels, 0);
    auto worldMakingInvisibleLevels = SR_FIELD(
        decltype(SDK::UWorld::MakingInvisibleLevels), UWorld, MakingInvisibleLevels, 0);
    auto levelOwningWorld = SR_FIELD(decltype(SDK::ULevel::OwningWorld), ULevel, OwningWorld, 0);
    auto baseGameStateAuthorityGameMode = SR_FIELD(
        decltype(SDK::AGameStateBase::AuthorityGameMode), AGameStateBase, AuthorityGameMode, 0);
    auto baseGameStatePlayerArray = SR_FIELD(
        decltype(SDK::AGameStateBase::PlayerArray), AGameStateBase, PlayerArray, 0);
    auto actorRole = SR_FIELD(decltype(SDK::AActor::Role), AActor, Role, 0);
    auto actorRootComponent = SR_FIELD(
        decltype(SDK::AActor::RootComponent), AActor, RootComponent, 0);
    auto controllerPawn = SR_FIELD(decltype(SDK::AController::Pawn), AController, Pawn, 0);
    auto controllerPlayerState = SR_FIELD(
        decltype(SDK::AController::PlayerState), AController, PlayerState, 0);
    auto playerSavedWorldTransform = SR_FIELD(
        decltype(SDK::FCrCharacterPlayerBaseSaveDataPerPlayer::WorldTransform),
        FCrCharacterPlayerBaseSaveDataPerPlayer, WorldTransform, PLUGIN_FIELD_NATIVE);
    auto levelActors = SR_FIELD(SDK::TArray<SDK::AActor*>, ULevel, Actors, PLUGIN_FIELD_NATIVE);
    auto childProperties = SR_FIELD(SDK::FField*, UStruct, ChildProperties, PLUGIN_FIELD_NATIVE);
    auto functionFlags = SR_FIELD(SDK::EFunctionFlags, UFunction, FunctionFlags, PLUGIN_FIELD_NATIVE);
    // ParmsSize is in the UFunction native ABI but omitted from generated SDK members.
    // This is the built-SDK request offset only; all runtime reads use the loader result.
    PluginFieldSpec parmsSize{
        "UFunction::ParmsSize", "UFunction", "ParmsSize", PLUGIN_FIELD_NATIVE,
        sizeof(std::uint16_t), 0xB6 };
    const bool sdkFieldsResolved = PluginMap::ResolveFields(scanner, self,
        worldGameState, worldAuthorityGameMode, worldLevels,
        worldMakingVisibleLevels, worldMakingInvisibleLevels, levelOwningWorld,
        baseGameStateAuthorityGameMode, baseGameStatePlayerArray,
        actorRole, actorRootComponent, controllerPawn, controllerPlayerState, playerSavedWorldTransform);
    const bool levelActorsResolved = PluginMap::ResolveField(scanner, self, levelActors,
        g_levelActorsMetadataRows, static_cast<std::uint32_t>(std::size(g_levelActorsMetadataRows)));
    const bool childPropertiesResolved = PluginMap::ResolveField(scanner, self, childProperties,
        g_childPropertiesMetadataRows, static_cast<std::uint32_t>(std::size(g_childPropertiesMetadataRows)));
    const bool functionFlagsResolved = PluginMap::ResolveField(scanner, self, functionFlags,
        g_functionFlagsMetadataRows, static_cast<std::uint32_t>(std::size(g_functionFlagsMetadataRows)));
    const bool parmsSizeResolved = PluginMap::ResolveField(scanner, self, parmsSize,
        g_parmsSizeMetadataRows, static_cast<std::uint32_t>(std::size(g_parmsSizeMetadataRows)));
    if (!sdkFieldsResolved || !levelActorsResolved || !childPropertiesResolved
        || !functionFlagsResolved || !parmsSizeResolved)
    {
        const PluginFieldSpec* sdkFields[]{
            &worldGameState, &worldAuthorityGameMode, &worldLevels, &worldMakingVisibleLevels,
            &worldMakingInvisibleLevels, &levelOwningWorld, &baseGameStateAuthorityGameMode,
            &baseGameStatePlayerArray, &actorRole, &actorRootComponent, &controllerPawn,
            &controllerPlayerState, &playerSavedWorldTransform
        };
        const PluginFieldSpec* invocationFields[]{ &levelActors, &childProperties, &functionFlags, &parmsSize };
        ReportUnresolvedFields(self, sdkFields, std::size(sdkFields));
        ReportUnresolvedFields(self, invocationFields, std::size(invocationFields));
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.LevelActorsField) = levelActors;
    static_cast<PluginFieldSpec&>(addresses.ChildPropertiesField) = childProperties;
    static_cast<PluginFieldSpec&>(addresses.FunctionFlagsField) = functionFlags;
    static_cast<PluginFieldSpec&>(addresses.ParmsSizeField) = parmsSize;
    addresses.Mapped.WorldGameState = worldGameState;
    addresses.Mapped.WorldAuthorityGameMode = worldAuthorityGameMode;
    addresses.Mapped.WorldLevels = worldLevels;
    addresses.Mapped.WorldMakingVisibleLevels = worldMakingVisibleLevels;
    addresses.Mapped.WorldMakingInvisibleLevels = worldMakingInvisibleLevels;
    addresses.Mapped.LevelOwningWorld = levelOwningWorld;
    addresses.Mapped.BaseGameStateAuthorityGameMode = baseGameStateAuthorityGameMode;
    addresses.Mapped.BaseGameStatePlayerArray = baseGameStatePlayerArray;
    addresses.Mapped.ActorRole = actorRole;
    addresses.Mapped.ActorRootComponent = actorRootComponent;
    addresses.Mapped.ControllerPawn = controllerPawn;
    addresses.Mapped.ControllerPlayerState = controllerPlayerState;
    static_cast<PluginFieldSpec&>(addresses.Mapped.PlayerSavedWorldTransform) = playerSavedWorldTransform;
    return true;
}

bool Fingerprints::ResolveMappedFacilityContracts(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    const bool gameStateResolved = ResolveMappedGameStateFields(self, scanner, addresses);
    const bool savedFacilityResolved = ResolveMappedSavedFacilityFields(self, scanner, addresses);
    const bool timelineResolved = ResolveMappedTimelineFields(self, scanner, addresses);
    const bool publicFlowResolved = ResolveMappedPublicFlowFields(self, scanner, addresses);
    const bool spawnerAndInfectionResolved = ResolveMappedSpawnerAndInfectionFields(self, scanner, addresses);
    const bool massActorFragmentResolved = ResolveMappedMassActorFragment(self, scanner, addresses);
    const bool flowPrivateFieldsResolved = ResolveFlowFields(self, scanner, addresses);
    const bool megamachineParametersResolved = ResolveMegamachineParameters(
        self, scanner, addresses);
    if (!gameStateResolved) ReportResolutionFailure(self, "ACrGameStateBase mapped fields");
    if (!savedFacilityResolved) ReportResolutionFailure(self, "saved facility fields");
    if (!timelineResolved) ReportResolutionFailure(self, "timeline event fields");
    if (!publicFlowResolved) ReportResolutionFailure(self, "public Flow and popup fields");
    if (!spawnerAndInfectionResolved) ReportResolutionFailure(self, "spawner and infection fields");
    if (!massActorFragmentResolved) ReportResolutionFailure(self, "FMassActorFragment::Actor and size");
    if (!flowPrivateFieldsResolved) ReportResolutionFailure(self, "private Flow fields or bounds");
    if (!megamachineParametersResolved) ReportResolutionFailure(self,
        "Forgotten Engine native parameter mappings");
    return gameStateResolved && savedFacilityResolved && timelineResolved && publicFlowResolved
        && spawnerAndInfectionResolved && massActorFragmentResolved && flowPrivateFieldsResolved
        && megamachineParametersResolved;
}

bool Fingerprints::ResolveMegamachineParameters(IPluginSelf* self,
    IPluginHookScanner* scanner, ResolvedAddresses& addresses)
{
    auto getSize = SR_PARAMS_SIZE(CrMegamachinesSubsystem, GetMegamachineState);
    auto getType = SR_PARAM(CrMegamachinesSubsystem, GetMegamachineState, InMegamachineType);
    auto getReturn = SR_PARAM(CrMegamachinesSubsystem, GetMegamachineState, ReturnValue);
    auto setSize = SR_PARAMS_SIZE(CrMegamachinesSubsystem, SetMegamachineState);
    auto setType = SR_PARAM(CrMegamachinesSubsystem, SetMegamachineState, InMegamachineType);
    auto setState = SR_PARAM(CrMegamachinesSubsystem, SetMegamachineState, InState);
    if (!PluginMap::ResolveFields(scanner, self, getSize, getType, getReturn,
        setSize, setType, setState))
    {
        const PluginFieldSpec* fields[]{
            &getSize, &getType, &getReturn, &setSize, &setType, &setState
        };
        ReportUnresolvedFields(self, fields, std::size(fields));
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.Mapped.MegamachineGetStateSize) = getSize;
    static_cast<PluginFieldSpec&>(addresses.Mapped.MegamachineGetStateType) = getType;
    static_cast<PluginFieldSpec&>(addresses.Mapped.MegamachineGetStateReturn) = getReturn;
    static_cast<PluginFieldSpec&>(addresses.Mapped.MegamachineSetStateSize) = setSize;
    static_cast<PluginFieldSpec&>(addresses.Mapped.MegamachineSetStateType) = setType;
    static_cast<PluginFieldSpec&>(addresses.Mapped.MegamachineSetStateValue) = setState;
    return true;
}

bool Fingerprints::ResolveMappedSpawnerAndInfectionFields(IPluginSelf* self,
    IPluginHookScanner* scanner, ResolvedAddresses& addresses)
{
    auto timer = SR_FIELD(decltype(SDK::AAbstractMassEnemySpawner::CreateMassEntityTimer),
        AAbstractMassEnemySpawner, CreateMassEntityTimer, 0);
    auto simpleSpawnerGuid = SR_FIELD(decltype(SDK::AAuAPSimpleMassSpawner::Guid),
        AAuAPSimpleMassSpawner, Guid, 0);
    auto aiSpawnerGuid = SR_FIELD(decltype(SDK::ACrAISpawner::SpawnerGuid),
        ACrAISpawner, SpawnerGuid, 0);
    auto infectionActors = SR_FIELD(decltype(SDK::ACrGameStateBase::InfectionActors),
        ACrGameStateBase, InfectionActors, 0);
    auto infectionDestroyed = SR_FIELD(decltype(SDK::FInfectionActorSaveData::bWasDestroyed),
        FInfectionActorSaveData, bWasDestroyed, PLUGIN_FIELD_NATIVE);
    auto spawnRequestGuid = SR_FIELD(decltype(SDK::FCrAISpawnRequestData::SpawnerGuid),
        FCrAISpawnRequestData, SpawnerGuid, PLUGIN_FIELD_NATIVE);
    auto entityConfigPath = SR_FIELD(decltype(SDK::FCrEntitySpawnData::EntityConfigDataPath),
        FCrEntitySpawnData, EntityConfigDataPath, PLUGIN_FIELD_NATIVE);
    auto foundableSpawnerGuid = SR_FIELD(decltype(SDK::FCrMassFoundableFragment::OwningSpawnerGuid),
        FCrMassFoundableFragment, OwningSpawnerGuid, PLUGIN_FIELD_NATIVE);
    auto foundableSpawnDataSpawnerGuid = SR_FIELD(
        decltype(SDK::FCrFoundableEntitySpawnData::OwningSpawnerGuid),
        FCrFoundableEntitySpawnData, OwningSpawnerGuid, PLUGIN_FIELD_NATIVE);
    auto persistentEntityId = SR_FIELD(decltype(SDK::FCrMassPersistentEntityID::ID),
        FCrMassPersistentEntityID, ID, PLUGIN_FIELD_NATIVE);
    if (!PluginMap::ResolveFields(scanner, self, timer, simpleSpawnerGuid, aiSpawnerGuid,
        infectionActors, infectionDestroyed, spawnRequestGuid, entityConfigPath,
        foundableSpawnerGuid, foundableSpawnDataSpawnerGuid, persistentEntityId))
    {
        const PluginFieldSpec* fields[]{
            &timer, &simpleSpawnerGuid, &aiSpawnerGuid, &infectionActors, &infectionDestroyed,
            &spawnRequestGuid, &entityConfigPath, &foundableSpawnerGuid,
            &foundableSpawnDataSpawnerGuid, &persistentEntityId
        };
        ReportUnresolvedFields(self, fields, std::size(fields));
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.Mapped.SpawnerTimer) = timer;
    static_cast<PluginFieldSpec&>(addresses.Mapped.SimpleSpawnerGuid) = simpleSpawnerGuid;
    static_cast<PluginFieldSpec&>(addresses.Mapped.AiSpawnerGuid) = aiSpawnerGuid;
    static_cast<PluginFieldSpec&>(addresses.Mapped.InfectionActors) = infectionActors;
    static_cast<PluginFieldSpec&>(addresses.Mapped.InfectionDestroyed) = infectionDestroyed;
    static_cast<PluginFieldSpec&>(addresses.Mapped.SpawnRequestGuid) = spawnRequestGuid;
    static_cast<PluginFieldSpec&>(addresses.Mapped.EntityConfigDataPath) = entityConfigPath;
    static_cast<PluginFieldSpec&>(addresses.Mapped.FoundableSpawnerGuid) = foundableSpawnerGuid;
    static_cast<PluginFieldSpec&>(addresses.Mapped.FoundableSpawnDataSpawnerGuid)
        = foundableSpawnDataSpawnerGuid;
    static_cast<PluginFieldSpec&>(addresses.Mapped.PersistentEntityId) = persistentEntityId;
    return true;
}

bool Fingerprints::ResolveMappedMassActorFragment(IPluginSelf* self,
    IPluginHookScanner* scanner, ResolvedAddresses& addresses)
{
    auto actor = SR_FIELD(decltype(SDK::FMassActorFragment::Actor),
        FMassActorFragment, Actor, PLUGIN_FIELD_NATIVE);
    std::int32_t sizeOffset = -1;
    std::uint32_t fragmentSize = 0;
    const bool actorSizeResolved = ResolveNativeField(scanner, self,
        "FMassActorFragment", "FMassActorFragment", nullptr, PLUGIN_FIELD_FLAG_NONE,
        sizeof(SDK::FMassActorFragment), -1, nullptr, 0, &sizeOffset, &fragmentSize);
    const bool actorResolved = PluginMap::ResolveFields(scanner, self, actor);
    const bool actorLayoutValid = actor.offset >= 0
        && actor.resolvedSize == sizeof(SDK::FMassActorFragment::Actor);
    const auto actorOffset = actor.offset >= 0 ? static_cast<std::uint32_t>(actor.offset) : 0U;
    const bool actorInBounds = actorSizeResolved && fragmentSize != 0 && actorLayoutValid
        && actorOffset <= fragmentSize
        && actor.resolvedSize <= fragmentSize - actorOffset;
    if (!actorResolved || !actorInBounds)
    {
        if (self && self->logger)
        {
            self->logger->Error(self,
                "Replay: mapped field contract rejected key = FMassActorFragment::Actor, resolved = %s, offset = %d, actualSize = %u, expectedSize = %u, fragmentSize = %u, compiledFragmentSize = %u, sizeRowOffset = %d, inBounds = %s",
                actorResolved ? "yes" : "no", actor.offset, actor.resolvedSize,
                static_cast<unsigned>(sizeof(SDK::FMassActorFragment::Actor)), fragmentSize,
                static_cast<unsigned>(sizeof(SDK::FMassActorFragment)), sizeOffset,
                actorInBounds ? "yes" : "no");
        }
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.Mapped.MassActorFragmentActor) = actor;
    addresses.MassActorFragmentSize = fragmentSize;
    return true;
}

bool Fingerprints::ResolveMappedGameStateFields(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    auto forgottenHelper = SR_FIELD(decltype(SDK::ACrGameStateBase::ForgottenEngineReplicationHelper),
        ACrGameStateBase, ForgottenEngineReplicationHelper, 0);
    auto mapMenuHelper = SR_FIELD(decltype(SDK::ACrGameStateBase::MapMenuDataReplicationHelper),
        ACrGameStateBase, MapMenuDataReplicationHelper, 0);
    auto doors = SR_FIELD(decltype(SDK::ACrGameStateBase::MegamachineDoors), ACrGameStateBase,
        MegamachineDoors, 0);
    auto customData = SR_FIELD(decltype(SDK::ACrGameStateBase::MegamachineDevicesCustomData),
        ACrGameStateBase, MegamachineDevicesCustomData, 0);
    auto timelineDevices = SR_FIELD(decltype(SDK::ACrGameStateBase::MegamachineTimelineDevices),
        ACrGameStateBase, MegamachineTimelineDevices, 0);
    auto forgottenState = SR_FIELD(
        decltype(SDK::ACrForgottenEngineReplicationHelper::ForgottenEngineState),
        ACrForgottenEngineReplicationHelper, ForgottenEngineState, 0);
    auto radiation = SR_FIELD(
        decltype(SDK::ACrMapMenuDataReplicationHelper::CurrentRadiationLevelReplicated),
        ACrMapMenuDataReplicationHelper, CurrentRadiationLevelReplicated, 0);
    auto radiationBordersCurrentLevel = SR_FIELD(
        decltype(SDK::UCrRadiationBordersSubsystem::CurrentRadiationLevel),
        UCrRadiationBordersSubsystem, CurrentRadiationLevel, 0);
    auto requiredCard = SR_FIELD(decltype(SDK::ACrMegamachineMainEngine::ItemNeededToUnlock),
        ACrMegamachineMainEngine, ItemNeededToUnlock, 0);
    if (!PluginMap::ResolveFields(scanner, self, forgottenHelper, mapMenuHelper, doors,
        customData, timelineDevices, forgottenState, radiation,
        radiationBordersCurrentLevel, requiredCard))
    {
        const PluginFieldSpec* fields[]{
            &forgottenHelper, &mapMenuHelper, &doors, &customData, &timelineDevices,
            &forgottenState, &radiation, &radiationBordersCurrentLevel, &requiredCard
        };
        ReportUnresolvedFields(self, fields, std::size(fields));
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.Mapped.GameStateForgottenEngineHelper) = forgottenHelper;
    static_cast<PluginFieldSpec&>(addresses.Mapped.MapMenuDataReplicationHelper) = mapMenuHelper;
    static_cast<PluginFieldSpec&>(addresses.Mapped.MegamachineDoors) = doors;
    static_cast<PluginFieldSpec&>(addresses.Mapped.MegamachineDevicesCustomData) = customData;
    static_cast<PluginFieldSpec&>(addresses.Mapped.MegamachineTimelineDevices) = timelineDevices;
    static_cast<PluginFieldSpec&>(addresses.Mapped.ForgottenEngineState) = forgottenState;
    static_cast<PluginFieldSpec&>(addresses.Mapped.RadiationLevel) = radiation;
    static_cast<PluginFieldSpec&>(addresses.Mapped.RadiationBordersCurrentLevel) =
        radiationBordersCurrentLevel;
    static_cast<PluginFieldSpec&>(addresses.Mapped.ItemNeededToUnlock) = requiredCard;
    return true;
}

bool Fingerprints::ResolveMappedSubsystemLookupFields(IPluginSelf* self,
    IPluginHookScanner* scanner, ResolvedAddresses& addresses)
{
    auto size = SR_PARAMS_SIZE(SubsystemBlueprintLibrary, GetWorldSubsystem);
    auto context = SR_PARAM(SubsystemBlueprintLibrary, GetWorldSubsystem, ContextObject);
    auto subsystemClass = SR_PARAM(SubsystemBlueprintLibrary, GetWorldSubsystem, Class_0);
    auto result = SR_PARAM(SubsystemBlueprintLibrary, GetWorldSubsystem, ReturnValue);
    if (!PluginMap::ResolveFields(scanner, self, size, context, subsystemClass, result))
    {
        const PluginFieldSpec* fields[]{ &size, &context, &subsystemClass, &result };
        ReportUnresolvedFields(self, fields, std::size(fields));
        return false;
    }
    addresses.Mapped.GetWorldSubsystemSize = size;
    addresses.Mapped.GetWorldSubsystemContext = context;
    addresses.Mapped.GetWorldSubsystemClass = subsystemClass;
    addresses.Mapped.GetWorldSubsystemReturn = result;
    return true;
}

bool Fingerprints::ResolveMappedSavedFacilityFields(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    auto inside = SR_FIELD(decltype(SDK::FMegamachineDoorSaveData::State_Inside),
        FMegamachineDoorSaveData, State_Inside, 0);
    auto outside = SR_FIELD(decltype(SDK::FMegamachineDoorSaveData::State_Outside),
        FMegamachineDoorSaveData, State_Outside, 0);
    auto opened = SR_FIELD(decltype(SDK::FMegamachineDoorSaveData::bWasOpened),
        FMegamachineDoorSaveData, bWasOpened, 0);
    auto externalLock = SR_FIELD(decltype(SDK::FMegamachineDoorSaveData::bExternalLock),
        FMegamachineDoorSaveData, bExternalLock, 0);
    auto unlocked = SR_FIELD(decltype(SDK::FMegamachineDoorSaveData::bWasUnlocked),
        FMegamachineDoorSaveData, bWasUnlocked, 0);
    auto activated = SR_FIELD(decltype(SDK::FMegamachineTimelineDeviceSaveData::bWasActivated),
        FMegamachineTimelineDeviceSaveData, bWasActivated, 0);
    auto state = SR_FIELD(decltype(SDK::FMegamachineTimelineDeviceSaveData::State),
        FMegamachineTimelineDeviceSaveData, State, 0);
    auto time = SR_FIELD(decltype(SDK::FMegamachineTimelineDeviceSaveData::CurrentTime),
        FMegamachineTimelineDeviceSaveData, CurrentTime, 0);
    if (!PluginMap::ResolveFields(scanner, self, inside, outside, opened, externalLock,
        unlocked, activated, state, time))
    {
        const PluginFieldSpec* fields[]{
            &inside, &outside, &opened, &externalLock, &unlocked, &activated, &state, &time
        };
        ReportUnresolvedFields(self, fields, std::size(fields));
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.Mapped.DoorInsideState) = inside;
    static_cast<PluginFieldSpec&>(addresses.Mapped.DoorOutsideState) = outside;
    static_cast<PluginFieldSpec&>(addresses.Mapped.DoorSaveWasOpened) = opened;
    static_cast<PluginFieldSpec&>(addresses.Mapped.DoorExternalLock) = externalLock;
    static_cast<PluginFieldSpec&>(addresses.Mapped.DoorUnlocked) = unlocked;
    static_cast<PluginFieldSpec&>(addresses.Mapped.TimelineDeviceActivated) = activated;
    static_cast<PluginFieldSpec&>(addresses.Mapped.TimelineDeviceState) = state;
    static_cast<PluginFieldSpec&>(addresses.Mapped.TimelineDeviceTime) = time;
    return true;
}

bool Fingerprints::ResolveMappedTimelineFields(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    auto state = SR_FIELD(decltype(SDK::ACrTimelineEvent::CurrentState),
        ACrTimelineEvent, CurrentState, 0);
    if (!PluginMap::ResolveFields(scanner, self, state))
    {
        const PluginFieldSpec* fields[]{ &state };
        ReportUnresolvedFields(self, fields, std::size(fields));
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.Mapped.TimelineCurrentState) = state;
#ifdef _DEBUG
    auto enemiesMustBeDead = SR_FIELD(
        decltype(SDK::ACrTimelineEvent::bAllEnemiesShouldBeDeadToComplete),
        ACrTimelineEvent, bAllEnemiesShouldBeDeadToComplete, 0);
    if (!PluginMap::ResolveFields(scanner, self, enemiesMustBeDead))
    {
        const PluginFieldSpec* fields[]{ &enemiesMustBeDead };
        ReportUnresolvedFields(self, fields, std::size(fields));
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.Mapped.TimelineAllEnemiesMustBeDead)
        = enemiesMustBeDead;
#endif
    return true;
}

bool Fingerprints::ResolveMappedPublicFlowFields(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    auto current = SR_FIELD(decltype(SDK::UCrFlowSubsystem::CurrentFlow), UCrFlowSubsystem,
        CurrentFlow, 0);
    auto currentEvent = SR_FIELD(decltype(SDK::UCrFlowSubsystem::CurrentFlowEvent),
        UCrFlowSubsystem, CurrentFlowEvent, 0);
    auto events = SR_FIELD(decltype(SDK::FCrFlowEventCombinedData::FlowEvents),
        FCrFlowEventCombinedData, FlowEvents, 0);
    auto image = SR_FIELD(decltype(SDK::UCrPopupWindowFlowEvent::Image),
        UCrPopupWindowFlowEvent, Image, 0);
    auto context = SR_FIELD(decltype(SDK::UCrPopupWindowFlowEvent::Context),
        UCrPopupWindowFlowEvent, Context, 0);
    auto contextValue = SR_FIELD(decltype(SDK::UCrPopupWindowFlowEvent::ContextValue),
        UCrPopupWindowFlowEvent, ContextValue, 0);
    auto waitTime = SR_FIELD(decltype(SDK::UCrWaitFlowEvent::Time), UCrWaitFlowEvent, Time, 0);
    auto waitWorld = SR_FIELD(decltype(SDK::UCrWaitFlowEvent::World), UCrWaitFlowEvent, World, 0);
    if (!PluginMap::ResolveFields(scanner, self, current, currentEvent, events, image,
        context, contextValue, waitTime, waitWorld))
    {
        const PluginFieldSpec* fields[]{
            &current, &currentEvent, &events, &image, &context, &contextValue, &waitTime, &waitWorld
        };
        ReportUnresolvedFields(self, fields, std::size(fields));
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.Mapped.FlowCurrent) = current;
    static_cast<PluginFieldSpec&>(addresses.Mapped.FlowCurrentEvent) = currentEvent;
    static_cast<PluginFieldSpec&>(addresses.Mapped.FlowEvents) = events;
    static_cast<PluginFieldSpec&>(addresses.Mapped.PopupImage) = image;
    static_cast<PluginFieldSpec&>(addresses.Mapped.PopupContext) = context;
    static_cast<PluginFieldSpec&>(addresses.Mapped.PopupContextValue) = contextValue;
    static_cast<PluginFieldSpec&>(addresses.Mapped.WaitTime) = waitTime;
    static_cast<PluginFieldSpec&>(addresses.Mapped.WaitWorld) = waitWorld;
    return true;
}
bool Fingerprints::ResolveFlowFields(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    const PluginFieldCandidate currentEventIndexRows[]{
        { 131596, 0xA8, sizeof(std::int32_t), 0, nullptr }
    };
    const PluginFieldCandidate flowActiveRows[]{
        { 131596, 0xAC, sizeof(bool), 0, nullptr }
    };
    PluginField<void> currentEventIndex{{
        "UCrFlowSubsystem::CurrentEventIndex", "UCrFlowSubsystem", "CurrentEventIndex",
        PLUGIN_FIELD_NATIVE, sizeof(std::int32_t), -1
    }};
    PluginField<void> flowActive{{
        "UCrFlowSubsystem::bFlowActive", "UCrFlowSubsystem", "bFlowActive",
        PLUGIN_FIELD_NATIVE, sizeof(bool), -1
    }};
    auto flowClassSize = SR_SIZE(UCrFlowSubsystem);
    const bool flowSizeResolved = PluginMap::ResolveFields(scanner, self, flowClassSize);
    const bool currentEventIndexResolved = ResolveNativeField(scanner, self,
        currentEventIndex.key, currentEventIndex.className, currentEventIndex.member,
        currentEventIndex.flags, currentEventIndex.size, currentEventIndex.builtOffset,
        currentEventIndexRows, static_cast<std::uint32_t>(std::size(currentEventIndexRows)),
        &currentEventIndex.offset, &currentEventIndex.resolvedSize);
    const bool flowActiveResolved = ResolveNativeField(scanner, self,
        flowActive.key, flowActive.className, flowActive.member, flowActive.flags,
        flowActive.size, flowActive.builtOffset, flowActiveRows,
        static_cast<std::uint32_t>(std::size(flowActiveRows)), &flowActive.offset,
        &flowActive.resolvedSize);
    const auto currentEventIndexOffset = static_cast<std::uint32_t>(currentEventIndex.offset);
    const auto flowActiveOffset = static_cast<std::uint32_t>(flowActive.offset);
    const bool eventIndexInBounds = flowClassSize.resolvedSize != 0 && currentEventIndex.offset >= 0
        && currentEventIndex.resolvedSize == sizeof(std::int32_t)
        && currentEventIndexOffset <= flowClassSize.resolvedSize
        && currentEventIndex.resolvedSize <= flowClassSize.resolvedSize - currentEventIndexOffset;
    const bool flowActiveInBounds = flowClassSize.resolvedSize != 0 && flowActive.offset >= 0
        && flowActive.resolvedSize == sizeof(bool)
        && flowActiveOffset <= flowClassSize.resolvedSize
        && flowActive.resolvedSize <= flowClassSize.resolvedSize - flowActiveOffset;
    const bool fieldsInBounds = flowSizeResolved && flowClassSize.resolvedSize != 0
        && currentEventIndexResolved && currentEventIndex.offset >= 0
        && currentEventIndex.resolvedSize == sizeof(std::int32_t)
        && currentEventIndexOffset <= flowClassSize.resolvedSize
        && currentEventIndex.resolvedSize <= flowClassSize.resolvedSize - currentEventIndexOffset
        && flowActiveResolved && flowActive.offset >= 0
        && flowActive.resolvedSize == sizeof(bool) && flowActiveOffset <= flowClassSize.resolvedSize
        && flowActive.resolvedSize <= flowClassSize.resolvedSize - flowActiveOffset;
    if (!fieldsInBounds)
    {
        if (self && self->logger)
        {
            self->logger->Error(self,
                "Replay: native field bounds rejected key = UCrFlowSubsystem::CurrentEventIndex, resolved = %s, offset = %d, actualSize = %u, expectedSize = %u, classSize = %u, inBounds = %s",
                currentEventIndexResolved ? "yes" : "no", currentEventIndex.offset,
                currentEventIndex.resolvedSize, static_cast<unsigned>(sizeof(std::int32_t)),
                flowClassSize.resolvedSize, eventIndexInBounds ? "yes" : "no");
            self->logger->Error(self,
                "Replay: native field bounds rejected key = UCrFlowSubsystem::bFlowActive, resolved = %s, offset = %d, actualSize = %u, expectedSize = %u, classSize = %u, inBounds = %s",
                flowActiveResolved ? "yes" : "no", flowActive.offset, flowActive.resolvedSize,
                static_cast<unsigned>(sizeof(bool)), flowClassSize.resolvedSize,
                flowActiveInBounds ? "yes" : "no");
        }
        return false;
    }
    addresses.Mapped.FlowCurrentEventIndex = currentEventIndex;
    addresses.Mapped.FlowActive = flowActive;
    return true;
}

bool Fingerprints::ResolveMappedInventoryContracts(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    const bool inventoryFieldsResolved = ResolveMappedInventoryFields(self, scanner, addresses);
    const bool storageItemFieldsResolved = ResolveMappedStorageItemFields(self, scanner, addresses);
    const bool itemFieldsResolved = ResolveMappedItemDataFields(self, scanner, addresses);
    const bool persistentIdFieldsResolved = ResolveMappedPersistentIdFields(self, scanner, addresses);
    return inventoryFieldsResolved && storageItemFieldsResolved && itemFieldsResolved
        && persistentIdFieldsResolved;
}

bool Fingerprints::ResolveMappedInventoryFields(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    auto input = SR_FIELD(decltype(SDK::FCrInventoryFragment::InputInventoryContainer),
        FCrInventoryFragment, InputInventoryContainer, PLUGIN_FIELD_NATIVE);
    auto main = SR_FIELD(decltype(SDK::FCrInventoryFragment::MainInventoryContainer),
        FCrInventoryFragment, MainInventoryContainer, PLUGIN_FIELD_NATIVE);
    auto items = SR_FIELD(decltype(SDK::FCrItemsStorageContainer::Items),
        FCrItemsStorageContainer, Items, PLUGIN_FIELD_NATIVE);
    auto inventoryType = SR_FIELD(decltype(SDK::UCrBuildingItemStorageComponent::InventoryType),
        UCrBuildingItemStorageComponent, InventoryType, 0);
    auto massActorComponent = SR_FIELD(decltype(SDK::UCrBuildingItemStorageComponent::MassActorComponent),
        UCrBuildingItemStorageComponent, MassActorComponent, 0);
    auto entityHandle = SR_FIELD(decltype(SDK::UCrMassActorComponent::EntityHandle),
        UCrMassActorComponent, EntityHandle, 0);
    if (!PluginMap::ResolveFields(scanner, self, input, main, items, inventoryType,
        massActorComponent, entityHandle))
    {
        const PluginFieldSpec* fields[]{
            &input, &main, &items, &inventoryType, &massActorComponent, &entityHandle
        };
        ReportUnresolvedFields(self, fields, std::size(fields));
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.Mapped.InventoryInput) = input;
    static_cast<PluginFieldSpec&>(addresses.Mapped.InventoryMain) = main;
    static_cast<PluginFieldSpec&>(addresses.Mapped.StorageItems) = items;
    static_cast<PluginFieldSpec&>(addresses.Mapped.InventoryType) = inventoryType;
    static_cast<PluginFieldSpec&>(addresses.Mapped.BuildingMassActorComponent) = massActorComponent;
    static_cast<PluginFieldSpec&>(addresses.Mapped.MassEntityHandle) = entityHandle;
    return true;
}

bool Fingerprints::ResolveMappedStorageItemFields(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    auto slotId = SR_FIELD(decltype(SDK::FCrStorageItem::SlotID), FCrStorageItem,
        SlotID, PLUGIN_FIELD_NATIVE);
    auto item = SR_FIELD(decltype(SDK::FCrStorageItem::Item), FCrStorageItem,
        Item, PLUGIN_FIELD_NATIVE);
    auto column = SR_FIELD(decltype(SDK::FCrStorageItem::Column), FCrStorageItem,
        Column, PLUGIN_FIELD_NATIVE);
    auto row = SR_FIELD(decltype(SDK::FCrStorageItem::Row), FCrStorageItem,
        Row, PLUGIN_FIELD_NATIVE);
    auto ownerSlot = SR_FIELD(decltype(SDK::FCrStorageItem::OwnerSlot), FCrStorageItem,
        OwnerSlot, PLUGIN_FIELD_NATIVE);
    auto itemTypeFilter = SR_FIELD(decltype(SDK::FCrStorageItem::ItemTypeFilter),
        FCrStorageItem, ItemTypeFilter, PLUGIN_FIELD_NATIVE);
    auto disabled = SR_FIELD(decltype(SDK::FCrStorageItem::bIsDisabled), FCrStorageItem,
        bIsDisabled, PLUGIN_FIELD_NATIVE);
    if (!PluginMap::ResolveFields(scanner, self, slotId, item, column, row,
        ownerSlot, itemTypeFilter, disabled))
    {
        const PluginFieldSpec* fields[]{
            &slotId, &item, &column, &row, &ownerSlot, &itemTypeFilter, &disabled
        };
        ReportUnresolvedFields(self, fields, std::size(fields));
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.Mapped.StorageSlotId) = slotId;
    static_cast<PluginFieldSpec&>(addresses.Mapped.StorageItem) = item;
    static_cast<PluginFieldSpec&>(addresses.Mapped.StorageColumn) = column;
    static_cast<PluginFieldSpec&>(addresses.Mapped.StorageRow) = row;
    static_cast<PluginFieldSpec&>(addresses.Mapped.StorageOwnerSlot) = ownerSlot;
    static_cast<PluginFieldSpec&>(addresses.Mapped.StorageItemTypeFilter) = itemTypeFilter;
    static_cast<PluginFieldSpec&>(addresses.Mapped.StorageDisabled) = disabled;
    return true;
}

bool Fingerprints::ResolveMappedItemDataFields(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    auto itemId = SR_FIELD(decltype(SDK::FAuSimpleItem::ItemId), FAuSimpleItem,
        ItemId, PLUGIN_FIELD_NATIVE);
    auto itemDataBase = SR_FIELD(decltype(SDK::FAuSimpleItem::ItemDataBase),
        FAuSimpleItem, ItemDataBase, PLUGIN_FIELD_NATIVE);
    auto count = SR_FIELD(decltype(SDK::FAuSimpleItem::Count), FAuSimpleItem,
        Count, PLUGIN_FIELD_NATIVE);
    auto itemIdHandle = SR_FIELD(decltype(SDK::FAuItemId::Handle), FAuItemId,
        Handle, PLUGIN_FIELD_NATIVE);
    auto stackingType = SR_FIELD(decltype(SDK::UAuItemDataBase::StackingType),
        UAuItemDataBase, StackingType, 0);
    auto maxStack = SR_FIELD(decltype(SDK::UAuItemDataBase::MaxStack), UAuItemDataBase, MaxStack, 0);
    auto uiItemType = SR_FIELD(decltype(SDK::UAuItemDataBase::UIItemType), UAuItemDataBase, UIItemType, 0);
    if (!PluginMap::ResolveFields(scanner, self, itemId, itemDataBase, count, itemIdHandle,
        stackingType, maxStack, uiItemType))
    {
        const PluginFieldSpec* fields[]{
            &itemId, &itemDataBase, &count, &itemIdHandle, &stackingType, &maxStack, &uiItemType
        };
        ReportUnresolvedFields(self, fields, std::size(fields));
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.Mapped.SimpleItemId) = itemId;
    static_cast<PluginFieldSpec&>(addresses.Mapped.ItemIdHandle) = itemIdHandle;
    static_cast<PluginFieldSpec&>(addresses.Mapped.SimpleItemDataBase) = itemDataBase;
    static_cast<PluginFieldSpec&>(addresses.Mapped.SimpleItemCount) = count;
    static_cast<PluginFieldSpec&>(addresses.Mapped.ItemStackingType) = stackingType;
    static_cast<PluginFieldSpec&>(addresses.Mapped.ItemMaxStack) = maxStack;
    static_cast<PluginFieldSpec&>(addresses.Mapped.ItemUiType) = uiItemType;
    return true;
}

bool Fingerprints::ResolveMappedPersistentIdFields(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    auto idHandleMap = SR_FIELD(decltype(SDK::UCrMassPersistentIDSubsystem::IDHandleMap),
        UCrMassPersistentIDSubsystem, IDHandleMap, 0);
    auto handleIdMap = SR_FIELD(decltype(SDK::UCrMassPersistentIDSubsystem::HandleIDMap),
        UCrMassPersistentIDSubsystem, HandleIDMap, 0);
    if (!PluginMap::ResolveFields(scanner, self, idHandleMap, handleIdMap))
    {
        const PluginFieldSpec* fields[]{ &idHandleMap, &handleIdMap };
        ReportUnresolvedFields(self, fields, std::size(fields));
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.Mapped.PersistentIdMap) = idHandleMap;
    static_cast<PluginFieldSpec&>(addresses.Mapped.PersistentHandleMap) = handleIdMap;
    return true;
}

#define REPLAY_NATIVE_PARAM(Module, Block, Member) \
    { #Block "::" #Member, "/Script/" #Module "." #Block, #Member, \
        static_cast<std::int32_t>(offsetof(SDK::Params::Block, Member)), \
        sizeof(SDK::Params::Block::Member), false }
#define REPLAY_NATIVE_PARAMS(Module, Block) \
    { #Block, "/Script/" #Module "." #Block, nullptr, -1, sizeof(SDK::Params::Block), false }

bool Fingerprints::VerifyNativeParameterLayouts(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    static_assert(std::is_same_v<decltype(SDK::Params::Actor_K2_TeleportTo::DestLocation), SDK::FVector>);
    static_assert(std::is_same_v<decltype(SDK::Params::Actor_K2_TeleportTo::DestRotation), SDK::FRotator>);
    static_assert(std::is_same_v<decltype(SDK::Params::Actor_K2_TeleportTo::ReturnValue), bool>);
    auto teleportSize = SR_PARAMS_SIZE(Actor, K2_TeleportTo);
    auto teleportLocation = SR_PARAM(Actor, K2_TeleportTo, DestLocation);
    auto teleportRotation = SR_PARAM(Actor, K2_TeleportTo, DestRotation);
    auto teleportResult = SR_PARAM(Actor, K2_TeleportTo, ReturnValue);
    // Request exact reflected sizes and a bool property, including its field mask.
    teleportLocation.flags = PLUGIN_FIELD_FLAG_NONE;
    teleportLocation.size = sizeof(SDK::FVector);
    teleportRotation.flags = PLUGIN_FIELD_FLAG_NONE;
    teleportRotation.size = sizeof(SDK::FRotator);
    teleportResult.flags = PLUGIN_FIELD_BITFIELD;
    teleportResult.size = sizeof(bool);
    auto stringToNameSize = SR_PARAMS_SIZE(KismetStringLibrary, Conv_StringToName);
    auto stringToNameInput = SR_PARAM(KismetStringLibrary, Conv_StringToName, InString);
    auto stringToNameOutput = SR_PARAM(KismetStringLibrary, Conv_StringToName, ReturnValue);
#ifdef MODLOADER_CLIENT_BUILD
    auto stringToTextSize = SR_PARAMS_SIZE(KismetTextLibrary, Conv_StringToText);
    auto stringToTextInput = SR_PARAM(KismetTextLibrary, Conv_StringToText, InString);
    auto stringToTextOutput = SR_PARAM(KismetTextLibrary, Conv_StringToText, ReturnValue);
    auto textToStringSize = SR_PARAMS_SIZE(KismetTextLibrary, Conv_TextToString);
    auto textToStringInput = SR_PARAM(KismetTextLibrary, Conv_TextToString, InText);
    auto textToStringOutput = SR_PARAM(KismetTextLibrary, Conv_TextToString, ReturnValue);
#endif
#ifdef _DEBUG
    auto storageEmptySize = SR_PARAMS_SIZE(CrStorageAsBuilding, IsStorageEmpty);
    auto storageEmptyOutput = SR_PARAM(CrStorageAsBuilding, IsStorageEmpty, ReturnValue);
#endif
    if (!PluginMap::DeclareFeatures(scanner, self, g_foundableVisibilityFeature))
    {
        return false;
    }
    PluginMap::ResolveFields(scanner, self,
        g_foundableVisibilitySize, g_foundableVisibilityInput);
    const bool nativeParameterFieldsResolved = PluginMap::ResolveFields(scanner, self,
        teleportSize, teleportLocation, teleportRotation, teleportResult,
        stringToNameSize, stringToNameInput, stringToNameOutput
#ifdef MODLOADER_CLIENT_BUILD
        , stringToTextSize, stringToTextInput, stringToTextOutput
        , textToStringSize, textToStringInput, textToStringOutput
#endif
#ifdef _DEBUG
        , storageEmptySize, storageEmptyOutput
#endif
    );
    if (!nativeParameterFieldsResolved)
    {
        return false;
    }
    static_cast<PluginFieldSpec&>(addresses.TeleportSize) = teleportSize;
    static_cast<PluginFieldSpec&>(addresses.TeleportLocation) = teleportLocation;
    static_cast<PluginFieldSpec&>(addresses.TeleportRotation) = teleportRotation;
    static_cast<PluginFieldSpec&>(addresses.TeleportResult) = teleportResult;
    static_cast<PluginFieldSpec&>(addresses.StringToNameSize) = stringToNameSize;
    static_cast<PluginFieldSpec&>(addresses.StringToNameInput) = stringToNameInput;
    static_cast<PluginFieldSpec&>(addresses.StringToNameOutput) = stringToNameOutput;
#ifdef MODLOADER_CLIENT_BUILD
    static_cast<PluginFieldSpec&>(addresses.StringToTextSize) = stringToTextSize;
    static_cast<PluginFieldSpec&>(addresses.StringToTextInput) = stringToTextInput;
    static_cast<PluginFieldSpec&>(addresses.StringToTextOutput) = stringToTextOutput;
    static_cast<PluginFieldSpec&>(addresses.TextToStringSize) = textToStringSize;
    static_cast<PluginFieldSpec&>(addresses.TextToStringInput) = textToStringInput;
    static_cast<PluginFieldSpec&>(addresses.TextToStringOutput) = textToStringOutput;
#endif
#ifdef _DEBUG
    static_cast<PluginFieldSpec&>(addresses.StorageEmptySize) = storageEmptySize;
    static_cast<PluginFieldSpec&>(addresses.StorageEmptyOutput) = storageEmptyOutput;
#endif
    static_cast<PluginFieldSpec&>(addresses.FoundableVisibilitySize) = g_foundableVisibilitySize;
    static_cast<PluginFieldSpec&>(addresses.FoundableVisibilityInput) = g_foundableVisibilityInput;
    const CompiledFieldContract contracts[]{
        REPLAY_NATIVE_PARAMS(Engine, Actor_GetLevel),
        REPLAY_NATIVE_PARAM(Engine, Actor_GetLevel, ReturnValue),
        REPLAY_NATIVE_PARAMS(Engine, ActorComponent_GetOwner),
        REPLAY_NATIVE_PARAM(Engine, ActorComponent_GetOwner, ReturnValue),
        REPLAY_NATIVE_PARAMS(Engine, SceneComponent_K2_GetComponentLocation),
        REPLAY_NATIVE_PARAM(Engine, SceneComponent_K2_GetComponentLocation, ReturnValue),
        REPLAY_NATIVE_PARAMS(Chimera, CrCharacterPlayerBase_GetCrAbilitySystemComponent),
        REPLAY_NATIVE_PARAM(Chimera, CrCharacterPlayerBase_GetCrAbilitySystemComponent, ReturnValue),
        REPLAY_NATIVE_PARAMS(Chimera, CrMegamachineDoor_GetState),
        REPLAY_NATIVE_PARAM(Chimera, CrMegamachineDoor_GetState, ReturnValue),
        REPLAY_NATIVE_PARAMS(Chimera, CrInfectionActor_GetGuid),
        REPLAY_NATIVE_PARAM(Chimera, CrInfectionActor_GetGuid, ReturnValue),
        REPLAY_NATIVE_PARAMS(Chimera, CrInfectionAreaVolume_GetGuid),
        REPLAY_NATIVE_PARAM(Chimera, CrInfectionAreaVolume_GetGuid, ReturnValue),
    };
    return VerifyCompiledFields(self, scanner, contracts, std::size(contracts));
}

#undef REPLAY_NATIVE_PARAMS
#undef REPLAY_NATIVE_PARAM

bool Fingerprints::BindAddress(IPluginHookScanner* scanner, IPluginSelf* self,
    std::uintptr_t& address, const char* key, const char* pattern)
{
    return BindAddress(scanner, self, address, key, pattern, PLUGIN_SCAN_FUNCTION_START);
}

bool Fingerprints::BindAddress(IPluginHookScanner* scanner, IPluginSelf* self,
    std::uintptr_t& address, const char* key, const char* pattern, int kind,
    std::int32_t resultOffset)
{
    address = ResolveNativeAddress(scanner, self, key, pattern, kind, -1, resultOffset);
    return address != 0;
}

bool Fingerprints::ResolveMassAdmission(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    const bool retirementBindingsResolved = BindAddress(scanner, self,
        addresses.BatchDestroyMassEntities, "FMassEntityManager::BatchDestroyEntities",
        "48 89 54 24 10 53 56 57 41 54 41 55 41 56 41 57 48 83 EC 70 8B 41 68 48 8D")
        && BindAddress(scanner, self, addresses.GetSpawnerActiveAiCount,
            "UMassEnemyAiHandlerSubsystem::GetActiveAiCount",
            ActiveAiCountPattern)
        && BindAddress(scanner, self, addresses.EnemySpawnerFragmentType,
            "FMassEnemySpawnerFragment::StaticStruct",
            nullptr);
    addresses.GetMassEnemyAiHandlerSubsystem = ResolveNativeAddress(scanner, self,
            "UWorld::GetSubsystem<UMassEnemyAiHandlerSubsystem>",
            EnemyAiHandlerSubsystemLocator, PLUGIN_SCAN_FUNCTION_START, 0);
    addresses.GetMassEntitySubsystem = ResolveNativeAddress(scanner, self,
            "UWorld::GetSubsystem<UMassEntitySubsystem>", nullptr,
            PLUGIN_SCAN_FUNCTION_START);
    addresses.IsMassEntityValid = ResolveNativeAddress(scanner, self, "FMassEntityManager::IsEntityValid",
            nullptr, PLUGIN_SCAN_FUNCTION_START);
    return retirementBindingsResolved && addresses.GetMassEnemyAiHandlerSubsystem != 0
        && addresses.GetMassEntitySubsystem != 0 && addresses.IsMassEntityValid != 0;
}

bool Fingerprints::ResolveMassAdmissionFields(IPluginSelf* self,
    IPluginHookScanner* scanner, ResolvedAddresses& addresses)
{
    const bool handlerMapResolved = ResolveNativeField(scanner, self,
        "UMassEnemyAiHandlerSubsystem::Spawners", "UMassEnemyAiHandlerSubsystem",
        "Spawners", PLUGIN_FIELD_FLAG_NONE,
        sizeof(SDK::TMap<SDK::FGuid, SDK::FMassEntityHandle>), 0x30,
        nullptr, 0, &addresses.HandlerSpawners.Offset, &addresses.HandlerSpawners.Size);
    const bool massEntityManagerResolved = ResolveNativeField(scanner, self,
        "UMassEntitySubsystem::EntityManager", "UMassEntitySubsystem", "EntityManager",
        PLUGIN_FIELD_NATIVE, 0x10, 0x38, g_massEntityManagerRows,
        static_cast<std::uint32_t>(std::size(g_massEntityManagerRows)),
        &addresses.MassEntityManager.Offset, &addresses.MassEntityManager.Size);
    return handlerMapResolved && addresses.HandlerSpawners.Offset >= 0
        && addresses.HandlerSpawners.Size == sizeof(SDK::TMap<SDK::FGuid, SDK::FMassEntityHandle>)
        && massEntityManagerResolved && addresses.MassEntityManager.Offset >= 0
        && addresses.MassEntityManager.Size == 0x10;
}

bool Fingerprints::ResolvePendingRequest(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.GetCrAISpawnRequestSubsystem = ResolveNativeAddress(scanner, self,
            "UWorld::GetSubsystem<UCrAISpawnRequestSubsystem>",
            AiSpawnRequestSubsystemLocator, PLUGIN_SCAN_FUNCTION_START, 0);
    return addresses.GetCrAISpawnRequestSubsystem != 0;
}

bool Fingerprints::ResolvePendingRequestField(IPluginSelf* self,
    IPluginHookScanner* scanner, ResolvedAddresses& addresses)
{
    const bool requestSetResolved = ResolveNativeField(scanner, self,
        "UCrAISpawnRequestSubsystem::Requests", "UCrAISpawnRequestSubsystem",
        "Requests", PLUGIN_FIELD_NATIVE, sizeof(CrAISpawnRequestMap), 0x30,
        g_spawnRequestsRows, static_cast<std::uint32_t>(std::size(g_spawnRequestsRows)),
        &addresses.SpawnRequests.Offset, &addresses.SpawnRequests.Size);
    return requestSetResolved
        && addresses.SpawnRequests.Offset >= 0
        && addresses.SpawnRequests.Size == sizeof(CrAISpawnRequestMap);
}

bool Fingerprints::ResolveOrdinarySpawner(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.GetMassEnemySpawnSubsystem = ResolveNativeAddress(scanner, self, "UWorld::GetSubsystem<UMassEnemySpawnSubsystem>",
        MassEnemySpawnSubsystemLocator, PLUGIN_SCAN_FUNCTION_START, 0);
    addresses.UnregisterExecutedSpawnerGuid = ResolveNativeAddress(scanner, self,
            "UMassEnemySpawnSubsystem::UnregisterExecutedMassEnemySpawnerGuid",
        "48 89 5C 24 10 57 48 83 EC 20 8B 42 04 48 8B DA 0B 42 08 48 8B F9 0B 02 0B 42 0C 0F 84 ?? ?? ?? ?? BA 10 00 00 00 48 8B CB E8 ?? ?? ?? ?? 48 81 C7 90 00 00 00 4C 8B C3 48 8B CF 8B D0 E8 ?? ?? ?? ?? 83 F8 FF 0F 84 ?? ?? ?? ?? 8B 47 08 3B 47 34 0F 84 ?? ?? ?? ?? BA 10 00 00 00",
            PLUGIN_SCAN_FUNCTION_START);
    return addresses.GetMassEnemySpawnSubsystem != 0
        && addresses.UnregisterExecutedSpawnerGuid != 0;
}

bool Fingerprints::ResolveOrdinarySpawnerFields(IPluginSelf* self,
    IPluginHookScanner* scanner, ResolvedAddresses& addresses)
{
    const bool finishedSetResolved = ResolveNativeField(scanner, self,
        "UMassEnemySpawnSubsystem::FinishedSpawnerGuids", "UMassEnemySpawnSubsystem",
        "FinishedSpawnerGuids", PLUGIN_FIELD_NATIVE, sizeof(SDK::TSet<SDK::FGuid>), 0x90,
        g_liveFinishedSpawnerGuidRows, static_cast<std::uint32_t>(std::size(g_liveFinishedSpawnerGuidRows)),
        &addresses.LiveFinishedSpawnerGuids.Offset,
        &addresses.LiveFinishedSpawnerGuids.Size);
    const PluginFieldCandidate finishedFlagCandidates[]{
        { 131596, 0x15, sizeof(bool), 0, nullptr }
    };
    auto fragmentSize = SR_SIZE(FMassEnemySpawnerFragment);
    const bool fragmentSizeResolved = PluginMap::ResolveFields(scanner, self, fragmentSize);
    const bool finishedFlagResolved = ResolveNativeField(scanner, self,
        "FMassEnemySpawnerFragment::bIsSavedAsFinished", "FMassEnemySpawnerFragment",
        "bIsSavedAsFinished", PLUGIN_FIELD_NATIVE, sizeof(bool), -1,
        finishedFlagCandidates, static_cast<std::uint32_t>(std::size(finishedFlagCandidates)),
        &addresses.SpawnerFinishedFlag.Offset, &addresses.SpawnerFinishedFlag.Size);
    addresses.SpawnerFragmentSize = fragmentSize.resolvedSize;
    return finishedSetResolved
        && fragmentSizeResolved && fragmentSize.resolvedSize != 0 && finishedFlagResolved
        && addresses.SpawnerFinishedFlag.Offset >= 0
        && addresses.SpawnerFinishedFlag.Size == sizeof(bool)
        && static_cast<std::uint32_t>(addresses.SpawnerFinishedFlag.Offset) <= fragmentSize.resolvedSize
        && addresses.SpawnerFinishedFlag.Size <= fragmentSize.resolvedSize
            - static_cast<std::uint32_t>(addresses.SpawnerFinishedFlag.Offset)
        && addresses.LiveFinishedSpawnerGuids.Offset >= 0
        && addresses.LiveFinishedSpawnerGuids.Size == sizeof(SDK::TSet<SDK::FGuid>);
}

bool Fingerprints::ResolveLiveDoorField(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.LiveDoorWasOpened.Offset = -1;
    addresses.LiveDoorWasOpened.Size = 0;
    const bool fieldResolved = ResolveNativeField(scanner, self,
        "ACrMegamachineDoor::bWasOpened", "ACrMegamachineDoor", "bWasOpened",
        PLUGIN_FIELD_NATIVE, sizeof(bool), -1,
        g_liveDoorWasOpenedRows, static_cast<std::uint32_t>(std::size(g_liveDoorWasOpenedRows)),
        &addresses.LiveDoorWasOpened.Offset, &addresses.LiveDoorWasOpened.Size);
    std::int32_t classSizeOffset = -1;
    const bool classSizeResolved = ResolveNativeField(scanner, self,
        "ACrMegamachineDoor", "ACrMegamachineDoor", nullptr,
        PLUGIN_FIELD_FLAG_NONE, sizeof(SDK::ACrMegamachineDoor), -1, nullptr, 0,
        &classSizeOffset, &addresses.LiveDoorClassSize);
    const bool fieldLayoutValid = fieldResolved && addresses.LiveDoorWasOpened.Offset >= 0
        && addresses.LiveDoorWasOpened.Size == sizeof(bool);
    const auto fieldOffset = addresses.LiveDoorWasOpened.Offset >= 0
        ? static_cast<std::uint32_t>(addresses.LiveDoorWasOpened.Offset) : 0U;
    const bool classSizeValid = classSizeResolved && addresses.LiveDoorClassSize >= sizeof(bool);
    const bool fieldInBounds = fieldLayoutValid && classSizeValid
        && fieldOffset <= addresses.LiveDoorClassSize
        && addresses.LiveDoorWasOpened.Size <= addresses.LiveDoorClassSize - fieldOffset;
    if (!fieldLayoutValid || !classSizeValid || !fieldInBounds)
    {
        if (self && self->logger)
        {
            self->logger->Error(self,
                "Replay: native field contract rejected key = ACrMegamachineDoor::bWasOpened, fieldResolved = %s, offset = %d, actualSize = %u, expectedSize = %u, classSizeResolved = %s, classSize = %u, compiledClassSize = %u, sizeRowOffset = %d, inBounds = %s",
                fieldResolved ? "yes" : "no", addresses.LiveDoorWasOpened.Offset,
                addresses.LiveDoorWasOpened.Size, static_cast<unsigned>(sizeof(bool)),
                classSizeResolved ? "yes" : "no", addresses.LiveDoorClassSize,
                static_cast<unsigned>(sizeof(SDK::ACrMegamachineDoor)), classSizeOffset,
                fieldInBounds ? "yes" : "no");
        }
        return false;
    }
    return true;
}

#ifdef _DEBUG
bool Fingerprints::ResolveDebugTimers(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.GetWorldTimerManager = ResolveNativeAddress(scanner, self, "UWorld::GetTimerManager",
            "48 8B 81 30 02 00 00 48 85 C0 74 08 48 8B 80 20 01 00 00 C3 48 8B 81 28",
            PLUGIN_SCAN_CODE);
    addresses.FindTimer = ResolveNativeAddress(scanner, self, "FTimerManager::FindTimer",
            FindTimerLocator,
            PLUGIN_SCAN_FUNCTION_START);
    addresses.ClearTimer = ResolveNativeAddress(scanner, self, "FTimerManager::InternalClearTimer",
            ClearTimerLocator,
            PLUGIN_SCAN_FUNCTION_START);
    return addresses.GetWorldTimerManager && addresses.FindTimer && addresses.ClearTimer;
}

bool Fingerprints::ResolveDebugSpawnerFragmentFields(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    // PDB-verified Client and Server CL-131596 fallbacks for private fragment members.
    const PluginFieldCandidate activatedCandidates[]{
        { 131596, 0x14, sizeof(bool), 0, nullptr }
    };
    const PluginFieldCandidate triggersDisabledCandidates[]{
        { 131596, 0x88, sizeof(bool), 0, nullptr }
    };
    const PluginFieldCandidate spawnDataCandidates[]{
        { 131596, 0x120, sizeof(SDK::FMassEnemySpawnerPreset), 0, nullptr }
    };
    bool activated = false;
    bool triggersDisabled = false;
    bool spawnData = false;
    activated = ResolveNativeField(scanner, self, "FMassEnemySpawnerFragment::bActivated",
        "FMassEnemySpawnerFragment", "bActivated", PLUGIN_FIELD_NATIVE, sizeof(bool), -1,
        activatedCandidates, static_cast<std::uint32_t>(std::size(activatedCandidates)),
        &addresses.SpawnerActivated.Offset, &addresses.SpawnerActivated.Size);
    triggersDisabled = ResolveNativeField(scanner, self,
        "FMassEnemySpawnerFragment::bTriggersDisabled", "FMassEnemySpawnerFragment",
        "bTriggersDisabled", PLUGIN_FIELD_NATIVE, sizeof(bool), -1, triggersDisabledCandidates,
        static_cast<std::uint32_t>(std::size(triggersDisabledCandidates)),
        &addresses.SpawnerTriggersDisabled.Offset, &addresses.SpawnerTriggersDisabled.Size);
    spawnData = ResolveNativeField(scanner, self, "FMassEnemySpawnerFragment::SpawnData",
        "FMassEnemySpawnerFragment", "SpawnData", PLUGIN_FIELD_NATIVE,
        sizeof(SDK::FMassEnemySpawnerPreset), -1, spawnDataCandidates,
        static_cast<std::uint32_t>(std::size(spawnDataCandidates)),
        &addresses.SpawnerSpawnData.Offset, &addresses.SpawnerSpawnData.Size);
    return activated && triggersDisabled && spawnData;
}
#endif

bool Fingerprints::ResolveRequired(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.IsPlayerInForgottenEngine = ResolveNativeAddress(scanner, self, "ACrCharacterPlayerBase::IsPlayerInForgottenEngine",
            "E8 ?? ?? ?? ?? 41 80 BE 60 0D 00 00 00", PLUGIN_SCAN_FUNCTION_START, 0);
    addresses.ReadActorNetMode = ResolveNativeAddress(scanner, self, "AActor::InternalGetNetMode",
        "48 89 5C 24 10 57 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 48 8B 9B 60 01 00 00",
        PLUGIN_SCAN_FUNCTION_START);
    addresses.GetGameplayTimeSeconds = ResolveNativeAddress(scanner, self,
        "UGameplayStatics::GetTimeSeconds",
        "48 83 EC 28 48 8B D1 41 B8 01 00 00 00 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 85 C0 74 ?? F2 0F 10 80 38 08 00 00 48 83 C4 28 C3 0F 57 C0 48 83 C4 28 C3",
        PLUGIN_SCAN_FUNCTION_START);
    addresses.GetWorldNumPlayerControllers = ResolveNativeAddress(scanner, self,
        "UWorld::GetNumPlayerControllers",
        "8B 81 78 02 00 00 C3 CC CC CC CC CC CC CC CC CC",
        PLUGIN_SCAN_CODE);
    addresses.GetWorldPlayerControllerIterator = ResolveNativeAddress(scanner, self,
        "UWorld::GetPlayerControllerIterator",
        "48 8D 81 70 02 00 00 C7 42 08 00 00 00 00 48 89 02 48 8B C2 C3",
        PLUGIN_SCAN_CODE);
    addresses.GetCharacterPlayerSaveData = ResolveNativeAddress(scanner, self,
        "ACrGameStateBase::GetCharacterPlayerSaveData",
        "48 89 74 24 18 57 48 83 EC 30 49 8B F0 48 8B F9 48 85 D2 0F 84",
        PLUGIN_SCAN_FUNCTION_START);
#ifdef MODLOADER_CLIENT_BUILD
    addresses.LoadPlayerCharacterData = ResolveNativeAddress(scanner, self,
        "ACrCharacterPlayerBase::LoadPlayerCharacterData",
        "48 89 5C 24 20 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 ?? ?? ?? ?? B8 40 13 00 00",
        PLUGIN_SCAN_FUNCTION_START);
#else
    addresses.LoadPlayerCharacterData = ResolveNativeAddress(scanner, self,
        "ACrCharacterPlayerBase::LoadPlayerCharacterData",
        "48 89 5C 24 20 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 ?? ?? ?? ?? B8 90 13 00 00",
        PLUGIN_SCAN_FUNCTION_START);
#endif
#ifdef MODLOADER_CLIENT_BUILD
    addresses.PreLoginAsync = ResolveNativeAddress(scanner, self,
        "ACrGameModeBase::PreLoginAsync",
        "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 78 FE FF FF 48 81 EC 88 02 00 00 48 8B 05 3D 7D D4 06 48 33 C4 48 89 85 70 01 00 00 4C 8B BD F0 01 00 00",
        PLUGIN_SCAN_FUNCTION_START);
    addresses.NetConnectionCleanUp = ResolveNativeAddress(scanner, self,
        "UNetConnection::CleanUp",
        "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 F8 48 81 EC 08 01 00 00 45 33 F6 48 8B F9 41 8B DE 44 39 71 50 7E 6E 45 8B FE 0F 1F 44 00 00 48 63 57 50 8B CB F7 D1 41 8B C6",
        PLUGIN_SCAN_FUNCTION_START);
#else
    addresses.PreLoginAsync = ResolveNativeAddress(scanner, self,
        "ACrGameModeBase::PreLoginAsync",
        "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 28 FE FF FF 48 81 EC D8 02 00 00 48 8B 05 4D 5B 4E 06 48 33 C4 48 89 85 C8 01 00 00 4C 8B BD 40 02 00 00",
        PLUGIN_SCAN_FUNCTION_START);
    addresses.NetConnectionCleanUp = ResolveNativeAddress(scanner, self,
        "UNetConnection::CleanUp",
        "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 D8 48 81 EC 28 01 00 00 45 33 F6 48 8B F9 41 8B DE 44 39 71 50 7E 6E 45 8B FE 0F 1F 44 00 00 48 63 57 50 8B CB F7 D1 41 8B C6",
        PLUGIN_SCAN_FUNCTION_START);
#endif
    addresses.HasRequiredCard = ResolveNativeAddress(scanner, self,
        "ACrMegamachineDoor::HasRequiredCard",
        "48 89 5C 24 10 57 48 83 EC 20 48 8B B9 78 03 00 00 48 8B D9 48 85 FF 74 ?? E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8D 50 30 48 63 40 38 3B 47 38",
        PLUGIN_SCAN_FUNCTION_START);
    addresses.SetRadiationLevel = ResolveNativeAddress(scanner, self,
        "UCrRadiationBordersSubsystem::SetRadiationLevel", nullptr,
        PLUGIN_SCAN_FUNCTION_START);
    const bool massAdmissionBindingsResolved = ResolveMassAdmission(self, scanner, addresses);
    const bool requestBindingsResolved = ResolvePendingRequest(self, scanner, addresses);
    const bool spawnerBindingsResolved = ResolveOrdinarySpawner(self, scanner, addresses);
    const bool foundableBindingsResolved = ResolveFoundable(self, scanner, addresses);
    const bool infectionBindingsResolved = ResolveInfection(self, scanner, addresses);
    const bool timelineDeviceBindingsResolved = ResolveTimelineDevice(self, scanner, addresses);
    const bool centralCoreSpawnerBindingsResolved =
        ResolveMassSpawner(self, scanner, addresses);
#ifdef _DEBUG
    const bool timelineEventBindingsResolved =
        BindAddress(scanner, self, addresses.TimelineEventOnPlay,
            "ACrTimelineEvent::OnPlay", TimelineEventOnPlayPattern, PLUGIN_SCAN_CODE)
        && BindAddress(scanner, self, addresses.TimelineEventOnCompleted,
            "ACrTimelineEvent::OnCompleted", TimelineEventOnCompletedPattern);
#endif
    addresses.RequiredReady = addresses.IsPlayerInForgottenEngine != 0
        && addresses.ReadActorNetMode != 0
        && addresses.GetGameplayTimeSeconds != 0
        && addresses.GetWorldNumPlayerControllers != 0
        && addresses.GetWorldPlayerControllerIterator != 0
        && addresses.GetCharacterPlayerSaveData != 0
        && addresses.LoadPlayerCharacterData != 0
        && addresses.PreLoginAsync != 0
        && addresses.NetConnectionCleanUp != 0
        && addresses.HasRequiredCard != 0
        && addresses.SetRadiationLevel != 0
        && spawnerBindingsResolved && massAdmissionBindingsResolved
        && requestBindingsResolved && foundableBindingsResolved && infectionBindingsResolved
        && timelineDeviceBindingsResolved && centralCoreSpawnerBindingsResolved;
#ifdef _DEBUG
    addresses.RequiredReady = timelineEventBindingsResolved && addresses.RequiredReady;
    if (!timelineEventBindingsResolved)
    {
        ReportResolutionFailure(self, "FE1 timeline event callbacks");
    }
#endif
    if (!addresses.RequiredReady) ReportResolutionFailure(self, "ResolveRequired");
    if (addresses.SetRadiationLevel == 0)
    {
        ReportResolutionFailure(self, "UCrRadiationBordersSubsystem::SetRadiationLevel");
    }
    if (!massAdmissionBindingsResolved) ReportResolutionFailure(self, "Mass admission bindings");
    if (!requestBindingsResolved) ReportResolutionFailure(self, "pending request bindings");
    if (!spawnerBindingsResolved) ReportResolutionFailure(self, "ordinary spawner bindings");
    if (!foundableBindingsResolved) ReportResolutionFailure(self, "foundable bindings");
    if (!infectionBindingsResolved) ReportResolutionFailure(self, "infection bindings");
    if (!timelineDeviceBindingsResolved) ReportResolutionFailure(self, "timeline device bindings");
    if (!centralCoreSpawnerBindingsResolved) ReportResolutionFailure(self, "Mass spawner bindings");
#ifdef _DEBUG
    addresses.RequiredReady = ResolveDebugTimers(self, scanner, addresses) && addresses.RequiredReady;
#endif
    return addresses.RequiredReady;
}

bool Fingerprints::ResolveFoundableMass(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.GetMassSaveSubsystem = ResolveNativeAddress(scanner, self,
        "UWorld::GetSubsystem<UCrMassSaveSubsystem>", MassSaveSubsystemLocator,
        PLUGIN_SCAN_FUNCTION_START, 0);
    addresses.FoundableGetIds = ResolveNativeAddress(scanner, self,
        "UWorld::GetSubsystem<UCrMassPersistentIDSubsystem>", PersistentIdSubsystemLocator,
        PLUGIN_SCAN_FUNCTION_START, 0);
    return addresses.GetMassSaveSubsystem != 0 && addresses.FoundableGetIds != 0
        && BindAddress(scanner, self, addresses.FoundableBuilt, "FMassEntityManager::IsEntityBuilt",
            "48 89 5C 24 18 48 89 54 24 10 57 48 83 EC 40 48 8B DA 48 8B F9 E8 96 00 00 00 84 C0 75 4B 48 8D")
        && BindAddress(scanner, self, addresses.FoundableFragment, "FMassEntityManager::InternalGetFragmentDataPtr",
            "48 89 5C 24 18 48 89 74 24 20 48 89 54 24 10 57 48 83 EC 30 49 8B F0 48 8B DA 48 8B F9 E8 2E 04")
        && BindAddress(scanner, self, addresses.FoundableInventoryType, "FCrInventoryFragment::StaticStruct", nullptr)
        && BindAddress(scanner, self, addresses.FoundableFragmentType, "FCrMassFoundableFragment::StaticStruct",
            nullptr)
        && BindAddress(scanner, self, addresses.FoundableWeakValid, "FWeakObjectPtr::IsValid",
            "A9 00 00 20 10 75 ?? 48 8B 5C 24 50", PLUGIN_SCAN_FUNCTION_START, -372);
}

bool Fingerprints::ResolveFoundableStorage(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    return BindAddress(scanner, self, addresses.FoundableStorageType, "FCrItemsStorageContainer::StaticStruct",
            StorageContainerStaticStructLocator)
        && BindAddress(scanner, self, addresses.FoundableInitialize, "UScriptStruct::InitializeStruct",
            "40 53 55 56 57 41 54 41 55 48 81 EC 88 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 70 45")
        && BindAddress(scanner, self, addresses.FoundableCopy, "UScriptStruct::CopyScriptStruct",
            "44 89 4C 24 20 4C 89 44 24 18 48 89 54 24 10 53 55 56 41 55 41 56 48 83 EC 70 41 8B F1 4D 8B F0")
        && BindAddress(scanner, self, addresses.FoundableDestroy, "UScriptStruct::DestroyStruct",
            "4C 8B DC 55 56 41 55 48 81 EC B0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 80 00 00 00")
        && BindAddress(scanner, self, addresses.FoundableRemove, "FCrItemsStorageContainer::RemoveItem",
            "48 89 5C 24 18 48 89 6C 24 20 57 48 83 EC 60 41 8B E8")
        && BindAddress(scanner, self, addresses.FoundableMerge, "FCrItemsStorageContainer::MergeOrAddItem",
            "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57 48 83 EC 50 8B 81 10 01")
        && BindAddress(scanner, self, addresses.FoundableDirty, "FFastArraySerializer::MarkArrayDirty",
            FastArrayDirtyLocator);
}

bool Fingerprints::ResolveFoundableItems(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.FoundableGetItems = ResolveNativeAddress(scanner, self,
        "UWorld::GetSubsystem<UAuItemDataBaseSubsystem>", ItemDataBaseSubsystemLocator,
        PLUGIN_SCAN_FUNCTION_START, 0);
    return addresses.FoundableGetItems != 0
        && BindAddress(scanner, self, addresses.FoundableRegister, "UAuItemDataBaseSubsystem::AddItemDataBase",
            "40 53 48 83 EC 60 48 63 41 38 48 8D 59 30 48 8B 49 30 4C 8D 04 C1 49 3B C8 74 29 0F 1F 44 00 00")
        && BindAddress(scanner, self, addresses.FoundableGenerate, "FAuItemId::Generate",
            "40 53 48 83 EC 30 48 8B D9 48 8D 4C 24 20 E8 ?? ?? ?? ?? 0F 10 00 48 8B C3 0F 11 03 48 83 C4 30");
}

bool Fingerprints::ResolveFoundable(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    return ResolveFoundableMass(self, scanner, addresses)
        && ResolveFoundableStorage(self, scanner, addresses)
        && ResolveFoundableItems(self, scanner, addresses);
}

bool Fingerprints::ResolveFoundableField(IPluginSelf* self,
    IPluginHookScanner* scanner, ResolvedAddresses& addresses)
{
    const PluginFieldCandidate ownershipCandidates[]{
        { 130045, 0xE0, sizeof(OwnershipMap), 0, nullptr },
        { 131596, 0xE0, 0x50, 0, nullptr }
    };
    return BindExactField(scanner, self, "UCrMassSaveSubsystem::FoundableEntitiesSpawnData",
            "UCrMassSaveSubsystem", "FoundableEntitiesSpawnData", 0xE0,
            sizeof(OwnershipMap), ownershipCandidates,
            static_cast<std::uint32_t>(std::size(ownershipCandidates)), addresses.FoundableOwnership);
}

bool Fingerprints::ResolveInfection(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    if (self == nullptr || scanner == nullptr)
    {
        return false;
    }

    addresses.SaveInfectionActorRawData = ResolveNativeAddress(scanner, self,
        "ACrGameStateBase::SaveInfectionActorRawData",
        "44 88 44 24 18 48 83 EC 38 8B 42 0C 0B 42 08 0B 42 04 0B 02 74 28",
        PLUGIN_SCAN_FUNCTION_START);
    return addresses.SaveInfectionActorRawData != 0;
}

bool Fingerprints::ResolveTimelineDevice(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.ConstructMapHelper = ResolveNativeAddress(scanner, self,
        "FScriptMapHelper::FScriptMapHelper(FMapProperty,Map)",
        "48 89 5C 24 08 57 48 83 EC 20 4C 8B 4A 70 48 8B D9 48 8B 4A 78 49 8B F8",
        PLUGIN_SCAN_FUNCTION_START);
    addresses.RemoveMapEntry = ResolveNativeAddress(scanner, self,
        "FScriptMapHelper::RemoveAt",
        "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 30 0F B6 41 30 41 8B F8 48",
        PLUGIN_SCAN_FUNCTION_START);
    return addresses.ConstructMapHelper != 0 && addresses.RemoveMapEntry != 0;
}

bool Fingerprints::ResolveMassSpawnerFunctions(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    addresses.RemoveExecutedGuid = ResolveNativeAddress(scanner, self,
        "TSet<FGuid,DefaultKeyFuncs<FGuid,0>,FDefaultSetAllocator>::Remove",
        "8B 3F 0F 1F 00 48 63 C2 48 8D 0C 40",
        PLUGIN_SCAN_FUNCTION_START, -1, -107);
    return addresses.RemoveExecutedGuid != 0 && addresses.GetMassSaveSubsystem != 0;
}

bool Fingerprints::ResolveMassSpawnerFields(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    using EntityRegistry = SDK::TMap<SDK::FCrMassPersistentEntityID, SDK::FCrEntitySpawnData>;
    using ExecutedSet = SDK::TSet<SDK::FGuid>;
    // Shared-map rows resolve first; these embedded rows remain offline fallbacks.
    const PluginFieldCandidate entityCandidates[]{
        {Build130045, EntityRegistrationsCandidateOffset, sizeof(EntityRegistry), 0, nullptr},
        {131596, 0x90, 0x50, 0, nullptr}
    };
    const PluginFieldCandidate executedCandidates[]{
        {Build130045, ExecutedSpawnerGuidsCandidateOffset, sizeof(ExecutedSet), 0, nullptr},
        {131596, 0x1D0, 0x50, 0, nullptr}
    };
    const bool entityRegistryResolved = ResolveNativeField(scanner, self,
            "UCrMassSaveSubsystem::EntitiesSpawnData", "UCrMassSaveSubsystem", "EntitiesSpawnData",
            PLUGIN_FIELD_NATIVE, sizeof(EntityRegistry), EntityRegistrationsCandidateOffset,
            entityCandidates, static_cast<std::uint32_t>(std::size(entityCandidates)),
            &addresses.MassEntities.Offset, &addresses.MassEntities.Size);
    const bool executedSetResolved = ResolveNativeField(scanner, self,
            "UCrMassSaveSubsystem::ExecutedSpawnersGuids", "UCrMassSaveSubsystem",
            "ExecutedSpawnersGuids", PLUGIN_FIELD_NATIVE, sizeof(ExecutedSet),
            ExecutedSpawnerGuidsCandidateOffset, executedCandidates,
            static_cast<std::uint32_t>(std::size(executedCandidates)),
            &addresses.ExecutedSpawnerGuids.Offset, &addresses.ExecutedSpawnerGuids.Size);
    return entityRegistryResolved && executedSetResolved
        && addresses.MassEntities.Size == sizeof(EntityRegistry)
        && addresses.ExecutedSpawnerGuids.Size == sizeof(ExecutedSet);
}

bool Fingerprints::ResolveMassSpawner(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    return ResolveMassSpawnerFunctions(self, scanner, addresses);
}

#ifdef MODLOADER_CLIENT_BUILD
bool Fingerprints::ResolvePresentation(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    return BindAddress(scanner, self, addresses.PopupExecute,
            "UCrPopupWindowFlowEvent::Execute", PopupExecutePattern)
        && BindAddress(scanner, self, addresses.ShowInfoPopupWindow,
            "ACrPlayerControllerBase::ShowInfoPopupWindow", ShowInfoPopupWindowPattern)
        && ResolveArtwork(self, scanner, addresses);
}

bool Fingerprints::ResolveArtwork(IPluginSelf* self, IPluginHookScanner* scanner,
    ResolvedAddresses& addresses)
{
    return BindAddress(scanner, self, addresses.CreateTransientTexture,
            "UTexture2D::CreateTransient", TextureCreateTransientPattern)
        && BindAddress(scanner, self, addresses.RetainObject,
            "UObject::AddRef", nullptr)
        && BindAddress(scanner, self, addresses.ReleaseObject,
            "UEStrongObjectPtr_Private::ReleaseUObject", UObjectReleaseRefPattern,
            PLUGIN_SCAN_CODE);
}
#endif
}
