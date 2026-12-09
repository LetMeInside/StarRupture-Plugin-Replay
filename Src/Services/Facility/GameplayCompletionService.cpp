/** Forwards native OnCompleted and publishes exact local completion to facility policies. */
#include "GameplayCompletionService.h"

#ifdef MODLOADER_CLIENT_BUILD
#include "Facilities/FacilityDefinition.h"
#include "Facilities/FacilityRegistry.h"
#include "Native/NativeApi.h"
#include "Services/Presentation/CompletionPresentation.h"
#include "Services/Presentation/CompletionPresentationPolicy.h"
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
    const CompletionPresentation::CompletionProof previous =
        CompletionPresentation::_completionCandidate;
    CompletionPresentation::CompletionProof candidate{};
    const SDK::ULevel* level = station != nullptr ? station->GetLevel() : nullptr;
    SDK::UWorld* world = level != nullptr ? level->OwningWorld : nullptr;

    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        if (facility->Completion != nullptr && facility->Completion->MatchesStation(station)
            && facility->OnLocalCompletionBeginning != nullptr)
        {
            candidate.World = world;
            candidate.Facility = facility;
            candidate.Classification = facility->OnLocalCompletionBeginning(station);
            break;
        }
    }

    CompletionPresentation::_completionCandidate = candidate;
    _original(station);
    CompletionPresentation::_completionCandidate = previous;

    const bool authoritativeReplayMutationAllowed =
        GameplayAuthorityService::AllowsGameplayMutation(world);
    for (const FacilityDefinition* facility : FacilityRegistry::Definitions())
    {
        if (authoritativeReplayMutationAllowed && facility->Completion != nullptr
            && facility->Completion->MatchesStation(station)
            && facility->OnLocalCompletion != nullptr)
        {
            bool rewardGranted = false;
            const bool accepted = facility->OnLocalCompletion(
                station, candidate.Classification, &rewardGranted);
            CompletionPresentation::ConfirmLocalCompletion(world, facility, accepted, rewardGranted);
        }
    }
}
}
#endif
