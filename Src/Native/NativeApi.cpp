/** Initializes and retires Replay's published native bindings. */
#include "NativeApi.h"
#include "plugin.h"

#ifdef MODLOADER_CLIENT_BUILD
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "CoreUObject_structs.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")
#endif

#include <cstddef>

namespace Replay
{
bool NativeApi::_ready = false;

#ifdef MODLOADER_CLIENT_BUILD
static_assert(sizeof(SDK::FName) == 8);
static_assert(sizeof(SDK::EPixelFormat) == 1);
static_assert(sizeof(NativeApi::NativeByteView64) == 16);
static_assert(offsetof(NativeApi::NativeByteView64, Num) == 8);

NativeApi::ClientFunctions NativeApi::_functions{};
NativeApi::AssetLookupFunctions NativeApi::_assets{};
#endif

bool NativeApi::Initialize(const ResolvedAddresses& addresses)
{
    if (!addresses.RequiredReady)
    {
        return false;
    }

#ifdef MODLOADER_CLIENT_BUILD
    ClientFunctions candidate{};
    BindGameplay(candidate, addresses);
    BindFoundables(candidate, addresses);
    BindPresentation(candidate, addresses);
    _functions = candidate;
#endif
    _ready = true;
    return true;
}

bool NativeApi::IsReady()
{
    return _ready;
}

void NativeApi::Shutdown() noexcept
{
#ifdef MODLOADER_CLIENT_BUILD
    _assets = {};
    _functions = {};
#endif
    _ready = false;
}

#ifdef MODLOADER_CLIENT_BUILD
const NativeApi::ClientFunctions& NativeApi::Functions()
{
    return _functions;
}

bool NativeApi::HasCompletionHooks()
{
    return _functions.MainEngineCompleted && _functions.FlowExecute && _functions.FlowDeactivate
        && _functions.PopupExecute && _functions.ShowInfoPopupWindow;
}

const NativeApi::AssetLookupFunctions& NativeApi::AssetLookup()
{
    return _assets;
}

bool NativeApi::BindAssetLookup(const IPluginEngineEvents& engine)
{
    if (!engine.GetStaticFindObjectByNameAddress || !engine.GetFindPackageAddress
        || !engine.GetLoadPackageAddress || !engine.GetPackageFullyLoadAddress)
    {
        return false;
    }
    AssetLookupFunctions candidate{};
    candidate.FindObjectByName = reinterpret_cast<AssetLookupFunctions::FindObject>(
        engine.GetStaticFindObjectByNameAddress());
    candidate.FindPackageByName = reinterpret_cast<AssetLookupFunctions::FindPackage>(
        engine.GetFindPackageAddress());
    candidate.LoadItemPackage = reinterpret_cast<AssetLookupFunctions::LoadPackage>(
        engine.GetLoadPackageAddress());
    candidate.FullyLoadPackage = reinterpret_cast<AssetLookupFunctions::FullyLoad>(
        engine.GetPackageFullyLoadAddress());
    if (!candidate.FindObjectByName || !candidate.FindPackageByName
        || !candidate.LoadItemPackage || !candidate.FullyLoadPackage)
    {
        return false;
    }

    _assets = candidate;
    return true;
}

void NativeApi::BindGameplay(ClientFunctions& candidate, const ResolvedAddresses& addresses)
{
    candidate.IsPlayerInForgottenEngine = reinterpret_cast<IsPlayerInForgottenEngineFunction>(addresses.IsPlayerInForgottenEngine);
    candidate.GetGameplayTimeSeconds = reinterpret_cast<GetGameplayTimeSecondsFunction>(addresses.GetGameplayTimeSeconds);
    candidate.GetMassEnemySpawnSubsystem = reinterpret_cast<GetMassEnemySpawnSubsystemFunction>(addresses.GetMassEnemySpawnSubsystem);
    candidate.GetMassEnemyAiHandlerSubsystem = reinterpret_cast<GetMassEnemyAiHandlerSubsystemFunction>(addresses.GetMassEnemyAiHandlerSubsystem);
    candidate.GetCrAISpawnRequestSubsystem = reinterpret_cast<GetCrAISpawnRequestSubsystemFunction>(addresses.GetCrAISpawnRequestSubsystem);
    candidate.GetMassEntitySubsystem = reinterpret_cast<GetMassEntitySubsystemFunction>(addresses.GetMassEntitySubsystem);
    candidate.IsMassEntityValid = reinterpret_cast<IsMassEntityValidFunction>(addresses.IsMassEntityValid);
    candidate.UnregisterExecutedSpawnerGuid = reinterpret_cast<UnregisterExecutedSpawnerGuidFunction>(addresses.UnregisterExecutedSpawnerGuid);
    candidate.HasRequiredCard = reinterpret_cast<HasRequiredCardFunction>(addresses.HasRequiredCard);
    candidate.GetMassSaveSubsystem = reinterpret_cast<GetMassSaveSubsystemFunction>(addresses.GetMassSaveSubsystem);
    candidate.SaveInfectionActorRawData = reinterpret_cast<SaveInfectionActorRawDataFunction>(addresses.SaveInfectionActorRawData);
    candidate.ConstructMapHelper = reinterpret_cast<ConstructMapHelperFunction>(addresses.ConstructMapHelper);
    candidate.RemoveMapEntry = reinterpret_cast<RemoveMapEntryFunction>(addresses.RemoveMapEntry);
    candidate.RemoveExecutedGuid = reinterpret_cast<RemoveExecutedGuidFunction>(addresses.RemoveExecutedGuid);
#ifdef _DEBUG
    candidate.GetWorldTimerManager = reinterpret_cast<GetWorldTimerManagerFunction>(addresses.GetWorldTimerManager);
    candidate.FindTimer = reinterpret_cast<FindTimerFunction>(addresses.FindTimer);
    candidate.ClearTimer = reinterpret_cast<ClearTimerFunction>(addresses.ClearTimer);
#endif
    candidate.LiveDoorWasOpened = addresses.LiveDoorWasOpened;
    candidate.LiveFinishedSpawnerGuids = addresses.LiveFinishedSpawnerGuids;
    candidate.HandlerSpawners = addresses.HandlerSpawners;
    candidate.MassEntityManager = addresses.MassEntityManager;
    candidate.SpawnRequests = addresses.SpawnRequests;
    candidate.MassEntities = addresses.MassEntities;
    candidate.MassExecuted = addresses.MassExecuted;
}

void NativeApi::BindFoundables(ClientFunctions& candidate, const ResolvedAddresses& addresses)
{
    candidate.FoundableGetIds = reinterpret_cast<FoundableGetIdsFunction>(addresses.FoundableGetIds);
    candidate.FoundableGetItems = reinterpret_cast<FoundableGetItemsFunction>(addresses.FoundableGetItems);
    candidate.FoundableValid = reinterpret_cast<FoundableValidFunction>(addresses.FoundableValid);
    candidate.FoundableBuilt = reinterpret_cast<FoundableBuiltFunction>(addresses.FoundableBuilt);
    candidate.FoundableFragment = reinterpret_cast<FoundableFragmentFunction>(addresses.FoundableFragment);
    candidate.FoundableInventoryType = reinterpret_cast<FoundableInventoryTypeFunction>(addresses.FoundableInventoryType);
    candidate.FoundableFragmentType = reinterpret_cast<FoundableFragmentTypeFunction>(addresses.FoundableFragmentType);
    candidate.FoundableStorageType = reinterpret_cast<FoundableStorageTypeFunction>(addresses.FoundableStorageType);
    candidate.FoundableInitialize = reinterpret_cast<FoundableInitializeFunction>(addresses.FoundableInitialize);
    candidate.FoundableCopy = reinterpret_cast<FoundableCopyFunction>(addresses.FoundableCopy);
    candidate.FoundableDestroy = reinterpret_cast<FoundableDestroyFunction>(addresses.FoundableDestroy);
    candidate.FoundableRemove = reinterpret_cast<FoundableRemoveFunction>(addresses.FoundableRemove);
    candidate.FoundableMerge = reinterpret_cast<FoundableMergeFunction>(addresses.FoundableMerge);
    candidate.FoundableInitializeSlots = reinterpret_cast<FoundableInitializeSlotsFunction>(addresses.FoundableInitializeSlots);
    candidate.FoundableAddSlot = reinterpret_cast<FoundableAddSlotFunction>(addresses.FoundableAddSlot);
    candidate.FoundableDirty = reinterpret_cast<FoundableDirtyFunction>(addresses.FoundableDirty);
    candidate.FoundableGenerate = reinterpret_cast<FoundableGenerateFunction>(addresses.FoundableGenerate);
    candidate.FoundableRegister = reinterpret_cast<FoundableRegisterFunction>(addresses.FoundableRegister);
    candidate.FoundableWeakValid = reinterpret_cast<FoundableWeakValidFunction>(addresses.FoundableWeakValid);
    candidate.FoundableOwnership = addresses.FoundableOwnership;
    candidate.FoundableExecuted = addresses.FoundableExecuted;
}

void NativeApi::BindPresentation(ClientFunctions& candidate, const ResolvedAddresses& addresses)
{
    candidate.MainEngineCompleted = reinterpret_cast<MainEngineCompletedFunction>(addresses.MainEngineCompleted);
    candidate.FlowExecute = reinterpret_cast<FlowExecuteFunction>(addresses.FlowExecute);
    candidate.FlowDeactivate = reinterpret_cast<FlowDeactivateFunction>(addresses.FlowDeactivate);
    candidate.PopupExecute = reinterpret_cast<PopupExecuteFunction>(addresses.PopupExecute);
    candidate.ShowInfoPopupWindow = reinterpret_cast<ShowInfoPopupWindowFunction>(addresses.ShowInfoPopupWindow);
    candidate.FTextFromWideString = reinterpret_cast<FTextFromWideStringFunction>(addresses.FTextFromWideString);
    candidate.CreateTransientTexture = reinterpret_cast<CreateTransientTextureFunction>(addresses.CreateTransientTexture);
    candidate.RetainObject = reinterpret_cast<RetainObjectFunction>(addresses.RetainObject);
    candidate.ReleaseObject = reinterpret_cast<ReleaseObjectFunction>(addresses.ReleaseObject);
}
#endif
}
