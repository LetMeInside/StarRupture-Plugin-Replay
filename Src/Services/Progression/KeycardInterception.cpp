/** Owns native card hook installation, policy dispatch, forwarding and retirement. */
#include "KeycardInterception.h"
#include "Facilities/FacilityDefinition.h"
#include "Facilities/FacilityRegistry.h"
#include "Services/GameplayAuthorityService.h"
#include "plugin_helpers.h"

#ifdef MODLOADER_CLIENT_BUILD
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")
#endif

namespace Replay
{
#ifdef MODLOADER_CLIENT_BUILD
HookHandle KeycardInterception::_hook = nullptr;
NativeApi::HasRequiredCardFunction KeycardInterception::_original = nullptr;
#endif

/** Installs a reversible per-door gate without changing serialized door or player state. */
bool KeycardInterception::Install(IPluginSelf* self)
{
#ifdef MODLOADER_CLIENT_BUILD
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
#else
    (void)self;
    return true;
#endif
}

void KeycardInterception::Shutdown(IPluginSelf* self)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (_hook != nullptr && self != nullptr && self->hooks != nullptr
        && self->hooks->Hooks != nullptr && self->hooks->Hooks->Remove != nullptr)
    {
        self->hooks->Hooks->Remove(_hook);
    }

    _hook = nullptr;
    _original = nullptr;
#else
    (void)self;
#endif
}

#ifdef MODLOADER_CLIENT_BUILD
/** Returns the native card result except when a registered policy denies access. */
bool __fastcall KeycardInterception::HasRequiredCardDetour(
    SDK::ACrMegamachineDoor* door)
{
    const auto policies = FacilityRegistry::Definitions();
    bool restrictionActive = false;
    const SDK::ULevel* level = door != nullptr ? door->GetLevel() : nullptr;
    SDK::UWorld* world = level != nullptr ? level->OwningWorld : nullptr;
    if (GameplayAuthorityService::AllowsGameplayMutation(world))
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
    const bool nativeValidationResult = nativeValidationCalled && _original(door);

#if defined(_DEBUG)
    for (const FacilityDefinition* facility : policies)
    {
        facility->ReportKeycardValidation(door, restrictionActive,
            nativeValidationCalled, nativeValidationResult);
    }
#endif
    return !restrictionActive && nativeValidationResult;
}
#endif
}
