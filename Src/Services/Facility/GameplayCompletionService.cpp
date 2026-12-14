/** Forwards native OnCompleted and publishes exact local completion to facility policies. */
#include "GameplayCompletionService.h"

#include "Facilities/FacilityDefinition.h"
#include "Facilities/FacilityRegistry.h"
#include "Native/NativeApi.h"
#ifdef MODLOADER_CLIENT_BUILD
#include "Services/Presentation/CompletionPresentation.h"
#endif
#include "Services/GameplayAuthorityService.h"
#include "plugin_helpers.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
IPluginSelf* GameplayCompletionService::_self = nullptr;
HookHandle GameplayCompletionService::_hook = nullptr;
NativeApi::MainEngineCompletedFunction GameplayCompletionService::_original = nullptr;

/** Installs a single shared OnCompleted hook when its native binding is available. */
bool GameplayCompletionService::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Hooks == nullptr
        || self->hooks->Hooks->Install == nullptr || self->hooks->Hooks->Remove == nullptr)
    {
        return false;
    }

    _self = self;
    _hook = self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(NativeApi::Functions().MainEngineCompleted),
        reinterpret_cast<void*>(&OnCompletedDetour), reinterpret_cast<void**>(&_original));
    if (_hook == nullptr || _original == nullptr)
    {
        Shutdown();
        return false;
    }
    LOG_INFO("Replay: shared gameplay completion hook installed");
    return true;
}

/** Removes the shared hook and clears its forwarding target before plugin shutdown. */
void GameplayCompletionService::Shutdown()
{
    if (_hook != nullptr && _self != nullptr && _self->hooks != nullptr
        && _self->hooks->Hooks != nullptr && _self->hooks->Hooks->Remove != nullptr)
    {
        _self->hooks->Hooks->Remove(_hook);
    }
    _hook = nullptr;
    _original = nullptr;
    _self = nullptr;
}

/** Preserves presentation's synchronous provenance around native completion forwarding. */
void __fastcall GameplayCompletionService::OnCompletedDetour(
    SDK::ACrMegamachineMainEngine* station)
{
    CompletionMessageClassification classification = CompletionMessageClassification::Unknown;
    const FacilityDefinition* completionFacility = nullptr;
    const SDK::ULevel* level = station != nullptr ? station->GetLevel() : nullptr;
    SDK::UWorld* world = level != nullptr ? (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) : nullptr;

    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        if (facility->MatchesCompletionStation != nullptr
            && facility->MatchesCompletionStation(station)
            && facility->OnLocalCompletionBeginning != nullptr)
        {
            completionFacility = facility;
            classification = facility->OnLocalCompletionBeginning(station);
            break;
        }
    }

#ifdef MODLOADER_CLIENT_BUILD
    const CompletionPresentation::CompletionProof previous =
        CompletionPresentation::_completionCandidate;
    CompletionPresentation::CompletionProof candidate{};
    if (completionFacility != nullptr && completionFacility->Completion != nullptr)
    {
        candidate.World = world;
        candidate.Facility = completionFacility;
        candidate.Classification = classification;
    }
    CompletionPresentation::_completionCandidate = candidate;
#endif
    _original(station);
#ifdef MODLOADER_CLIENT_BUILD
    CompletionPresentation::_completionCandidate = previous;
#endif

    const bool authoritativeReplayMutationAllowed =
        GameplayAuthorityService::AllowsGameplayMutation(world);
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        if (authoritativeReplayMutationAllowed && facility->MatchesCompletionStation != nullptr
            && facility->MatchesCompletionStation(station)
            && facility->OnLocalCompletion != nullptr)
        {
            bool rewardGranted = false;
            const bool accepted = facility->OnLocalCompletion(
                station, classification, &rewardGranted);
#ifdef MODLOADER_CLIENT_BUILD
            CompletionPresentation::ConfirmLocalCompletion(world, facility, accepted, rewardGranted);
#endif
        }
    }
}
}
