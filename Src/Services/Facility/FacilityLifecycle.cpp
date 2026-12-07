/** Implements Replay's existing per-facility save-load and teardown transitions. */
#include "FacilityLifecycle.h"
#include "FacilityRuntimeState.h"
#include "Native/NativeApi.h"
#include "Facilities/FacilityDefinition.h"
#include "Facilities/FacilityRegistry.h"
#include "Services/Progression/KeycardInterception.h"
#include "plugin_interface.h"

namespace Replay
{
IPluginSelf* FacilityLifecycle::_runtimeSelf = nullptr;

/** Caches ModLoader's current-world accessor after runtime interfaces are assigned. */
bool FacilityLifecycle::InitializeRuntime(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Engine == nullptr
        || self->hooks->Engine->GetSdkGlobals == nullptr
        || self->hooks->Engine->PostToGameThread == nullptr
        || self->hooks->Engine->IsGameThread == nullptr || !Replay::NativeApi::IsReady())
    {
        return false;
    }

#ifdef MODLOADER_CLIENT_BUILD
    if (Replay::NativeApi::Functions().IsPlayerInForgottenEngine == nullptr)
    {
        return false;
    }
#endif

    _runtimeSelf = self;
    const auto facilities = FacilityRegistry::Definitions();
#ifdef MODLOADER_CLIENT_BUILD
    for (const FacilityDefinition* facility : facilities)
    {
        (void)facility->ResetPlan();
    }
#else
    (void)facilities;
#endif
    return true;
}

IPluginSelf* FacilityLifecycle::RuntimeSelf()
{
    return _runtimeSelf;
}

void FacilityLifecycle::ShutdownRuntime()
{
    const auto facilities = FacilityRegistry::Definitions();
    for (const FacilityDefinition* facility : facilities)
    {
        facility->OnWorldEnding(nullptr);
    }

    KeycardInterception::Shutdown(_runtimeSelf);
    _runtimeSelf = nullptr;
#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
    for (const FacilityDefinition* facility : facilities)
    {
        facility->ClearKeycardDiagnostics();
    }
#endif
}

SaveLoadAdmission FacilityLifecycle::MarkSaveLoaded(FacilityRuntimeState& state, SDK::UWorld* currentWorld)
{
    if (state.ResetBatchAttempted && state.ResetBatchWorld == currentWorld)
    {
        return SaveLoadAdmission::OrdinaryAttempted;
    }

    if (state.FinaleReplayAttempted && state.FinaleReplayWorld == currentWorld)
    {
        return SaveLoadAdmission::FinaleAttempted;
    }

    state.EligibleWorld = nullptr;
    state.ObservedSpawnerGuids.clear();
    state.ResetBatchAttempted = false;
    state.ResetBatchApplied = false;
    state.ResetBatchWorld = nullptr;
    state.ResetSpawnerGuids.clear();
    state.FinaleReplayAttempted = false;
    state.FinaleReplayPrepared = false;
    state.FinaleActorEvaluationQueued = false;
    state.FinaleReplayLevel = nullptr;
    state.FinaleActorBeginPlayMask = 0;
    state.FinaleChildTimelineMask = 0;
    state.FinaleRadiationBefore = -1;
    state.FinaleReplayWorld = nullptr;
    state.PendingRearmWorld = currentWorld;
    state.SaveLoadRearmPending = state.PendingRearmWorld != nullptr;
    return state.SaveLoadRearmPending ? SaveLoadAdmission::Pending : SaveLoadAdmission::WorldUnavailable;
}

void FacilityLifecycle::ConsumeSaveLoad(FacilityRuntimeState& state)
{
    state.SaveLoadRearmPending = false;
    state.PendingRearmWorld = nullptr;
}

/** Cancels pending or admitted state when its exact world ends. */
void FacilityLifecycle::Cancel(FacilityRuntimeState& state, SDK::UWorld* world)
{
    if (world == nullptr || world == state.PendingRearmWorld)
    {
        state.SaveLoadRearmPending = false;
        state.PendingRearmWorld = nullptr;
        state.RuntimeEvaluationQueued = false;
    }

    if (world == nullptr || world == state.EligibleWorld || world == state.ResetBatchWorld)
    {
        state.EligibleWorld = nullptr;
        state.ObservedSpawnerGuids.clear();
        state.ResetBatchAttempted = false;
        state.ResetBatchApplied = false;
        state.ResetBatchWorld = nullptr;
        state.ResetSpawnerGuids.clear();
    }

    if (world == nullptr || world == state.FinaleReplayWorld)
    {
        state.FinaleReplayAttempted = false;
        state.FinaleReplayPrepared = false;
        state.FinaleActorEvaluationQueued = false;
        state.FinaleChildTimelineMask = 0;
        state.FinaleReplayLevel = nullptr;
        state.FinaleActorBeginPlayMask = 0;
        state.FinaleReplayWorld = nullptr;
    }
}
}
