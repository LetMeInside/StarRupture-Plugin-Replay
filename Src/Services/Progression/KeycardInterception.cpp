/** Owns native card hook installation, policy dispatch, forwarding and retirement. */
#include "KeycardInterception.h"
#include "Facilities/FacilityDefinition.h"
#include "Facilities/FacilityRegistry.h"
#include "plugin_helpers.h"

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
        || self->hooks->Hooks->Install == nullptr || self->hooks->Hooks->Remove == nullptr
        || !Replay::NativeApi::Functions().HasRequiredCard)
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
    for (const FacilityDefinition* facility : policies)
    {
        if (facility->RestrictKeycard(door))
        {
            restrictionActive = true;
            break;
        }
    }
    bool nativeValidationCalled = false;
    bool nativeValidationResult = false;
    if (!restrictionActive && _original != nullptr)
    {
        nativeValidationCalled = true;
        nativeValidationResult = _original(door);
    }

#if defined(_DEBUG)
    for (const FacilityDefinition* facility : policies)
    {
        facility->ReportKeycardValidation(door, restrictionActive,
            nativeValidationCalled, nativeValidationResult);
    }
#endif
    return !restrictionActive && nativeValidationCalled && nativeValidationResult;
}
#endif
}
