/** Implements Replay's existing per-facility save-load and teardown transitions. */
#include "FacilityLifecycle.h"
#include "FacilityRuntimeState.h"
#include "FacilityVacancyLifecycle.h"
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
        || self->hooks->Engine->RegisterOnTick == nullptr
        || self->hooks->Engine->UnregisterOnTick == nullptr
        || self->hooks->Engine->IsGameThread == nullptr || !Replay::NativeApi::IsReady())
    {
        return false;
    }


    _runtimeSelf = self;
    const auto facilities = FacilityRegistry::Definitions();
    for (const FacilityDefinition* facility : facilities)
    {
        (void)facility->ResetPlan();
    }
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
        FacilityVacancyLifecycle::EndWorld(facility->RuntimeState(), nullptr);
        facility->OnWorldEnding(nullptr);
    }

    KeycardInterception::Shutdown(_runtimeSelf);
    _runtimeSelf = nullptr;
#ifdef _DEBUG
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

    state.EligibleWorld = nullptr;
    state.ObservedSpawnerGuids.clear();
    state.ResetBatchAttempted = false;
    state.ResetBatchApplied = false;
    state.ResetBatchMutationStarted = false;
    state.FoundableRepresentationRetryPending = false;
    state.FoundableRepresentationUsesInputContainer = false;
    state.FoundableRepresentationPersistentId = 0;
    state.FoundableRepresentationSpawnerGuid = {};
    state.ResetBatchWorld = nullptr;
    state.ResetSpawnerGuids.clear();
    state.RegenerationRadiationBefore = -1;
    state.RuntimeEvaluationQueued = false;
    state.QueuedContinuationIdentity = 0;
    state.PendingRearmWorld = currentWorld;
    state.SaveLoadRearmPending = state.PendingRearmWorld != nullptr;
    state.SaveLoadAdmissionDeferred = false;
    state.ResetCellResidencyKnown = false;
    return state.SaveLoadRearmPending ? SaveLoadAdmission::Pending : SaveLoadAdmission::WorldUnavailable;
}

void FacilityLifecycle::ConsumeSaveLoad(FacilityRuntimeState& state)
{
    state.SaveLoadRearmPending = false;
    state.SaveLoadAdmissionDeferred = false;
    state.PendingRearmWorld = nullptr;
    state.QueuedContinuationIdentity = 0;
}

/** Cancels pending or admitted state when its exact world ends. */
void FacilityLifecycle::Cancel(FacilityRuntimeState& state, SDK::UWorld* world)
{
    if (world == nullptr || world == state.PendingRearmWorld)
    {
        state.SaveLoadRearmPending = false;
        state.SaveLoadAdmissionDeferred = false;
        state.PendingRearmWorld = nullptr;
        state.RuntimeEvaluationQueued = false;
        state.QueuedContinuationIdentity = 0;
        state.FoundableRepresentationRetryPending = false;
        state.FoundableRepresentationUsesInputContainer = false;
        state.FoundableRepresentationPersistentId = 0;
        state.FoundableRepresentationSpawnerGuid = {};
    }

    if (world == nullptr || world == state.EligibleWorld || world == state.ResetBatchWorld)
    {
        state.EligibleWorld = nullptr;
        state.ObservedSpawnerGuids.clear();
        state.ResetBatchAttempted = false;
        state.ResetBatchApplied = false;
        state.ResetBatchMutationStarted = false;
        state.FoundableRepresentationRetryPending = false;
        state.FoundableRepresentationUsesInputContainer = false;
        state.FoundableRepresentationPersistentId = 0;
        state.FoundableRepresentationSpawnerGuid = {};
        state.ResetBatchWorld = nullptr;
        state.ResetSpawnerGuids.clear();
    }

}
}
