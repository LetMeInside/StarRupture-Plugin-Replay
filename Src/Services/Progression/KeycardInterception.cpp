/** Owns native card hook installation, policy dispatch, forwarding and retirement. */
#include "Native/NativeApi.h"
#include "Config/Config.h"
#include "KeycardInterception.h"
#include "Services/Diagnostics/DebugPerformanceInstrumentation.h"
#include "Facilities/FacilityDefinition.h"
#include "Facilities/FacilityRegistry.h"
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
HookHandle KeycardInterception::_hook = nullptr;
NativeApi::HasRequiredCardFunction KeycardInterception::_original = nullptr;

/** Installs a reversible per-door gate without changing serialized door or player state. */
bool KeycardInterception::Install(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Hooks == nullptr
        || self->hooks->Hooks->Install == nullptr || self->hooks->Hooks->Remove == nullptr)
    {
        return false;
    }

    _original = nullptr;
    _hook = self->hooks->Hooks->Install(reinterpret_cast<std::uintptr_t>(Replay::NativeApi::Functions().HasRequiredCard),
        reinterpret_cast<void*>(&KeycardInterception::HasRequiredCardDetour),
        reinterpret_cast<void**>(&_original));
    if (_hook == nullptr || _original == nullptr)
    {
        if (_hook != nullptr && self->hooks->Hooks->Remove != nullptr)
        {
            self->hooks->Hooks->Remove(_hook);
        }

        _hook = nullptr;
        _original = nullptr;
        LOG_ERROR("Replay: RedKeycard progression hook installation failed");
        return false;
    }

    LOG_INFO("Replay: RedKeycard progression restriction installed at native door validation");
    return true;
}

void KeycardInterception::Shutdown(IPluginSelf* self)
{
    if (_hook != nullptr && self != nullptr && self->hooks != nullptr
        && self->hooks->Hooks != nullptr && self->hooks->Hooks->Remove != nullptr)
    {
        self->hooks->Hooks->Remove(_hook);
    }

    _hook = nullptr;
    _original = nullptr;
}

/** Returns the native card result except when a registered policy denies access. */
bool __fastcall KeycardInterception::HasRequiredCardDetour(
    SDK::ACrMegamachineDoor* door)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::HasRequiredCardDetour);
    const auto policies = FacilityRegistry::Definitions();
    bool restrictionActive = false;
    const SDK::ULevel* level = door != nullptr ? door->GetLevel() : nullptr;
    SDK::UWorld* world = level != nullptr ? (*NativeApi::Functions().Mapped.LevelOwningWorld.In(level)) : nullptr;
    if (ReplayConfig::IsEnabled() && GameplayAuthorityService::AllowsGameplayMutation(world))
    {
        for (const FacilityDefinition* facility : policies)
        {
            if (facility->RestrictKeycard(door))
            {
                restrictionActive = true;
                break;
            }
        }
    }
    const bool nativeValidationCalled = _original != nullptr;
    bool nativeValidationResult = false;
    if (nativeValidationCalled)
    {
        REPLAY_PERF_FORWARD(replayPerformanceScope, nativeValidationResult = _original(door));
    }

#if defined(_DEBUG)
    for (const FacilityDefinition* facility : policies)
    {
        facility->ReportKeycardValidation(door, restrictionActive,
            nativeValidationCalled, nativeValidationResult);
    }
#endif
    return !restrictionActive && nativeValidationResult;
}
}
