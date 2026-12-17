/** Owns the unconditional native radiation reduction guard. */
#include "Native/NativeApi.h"
#include "RadiationProtectionPolicy.h"
#include "RadiationProtectionService.h"
#include "Services/Diagnostics/DebugPerformanceInstrumentation.h"
#include "plugin_helpers.h"

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Chimera_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
HookHandle RadiationProtectionService::_hook = nullptr;
NativeApi::SetRadiationLevelFunction RadiationProtectionService::_original = nullptr;

bool RadiationProtectionService::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Hooks == nullptr
        || self->hooks->Hooks->Install == nullptr || self->hooks->Hooks->Remove == nullptr
        || !NativeApi::IsReady() || NativeApi::Functions().SetRadiationLevel == nullptr)
    {
        return false;
    }

    _original = nullptr;
    _hook = self->hooks->Hooks->Install(
        reinterpret_cast<std::uintptr_t>(NativeApi::Functions().SetRadiationLevel),
        reinterpret_cast<void*>(&RadiationProtectionService::SetRadiationLevelDetour),
        reinterpret_cast<void**>(&_original));
    if (_hook == nullptr || _original == nullptr)
    {
        if (_hook != nullptr)
        {
            self->hooks->Hooks->Remove(_hook);
        }
        _hook = nullptr;
        _original = nullptr;
        LOG_ERROR("Replay: required native radiation protection hook installation failed");
        return false;
    }

    LOG_INFO("Replay: native radiation reduction protection installed");
    return true;
}

void RadiationProtectionService::Shutdown(IPluginSelf* self)
{
    if (_hook != nullptr && self != nullptr && self->hooks != nullptr
        && self->hooks->Hooks != nullptr && self->hooks->Hooks->Remove != nullptr)
    {
        self->hooks->Hooks->Remove(_hook);
    }
    _hook = nullptr;
    _original = nullptr;
}

void __fastcall RadiationProtectionService::SetRadiationLevelDetour(
    SDK::UCrRadiationBordersSubsystem* subsystem, std::int32_t requestedLevel)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::SetRadiationLevelDetour);
    const auto* currentLevel = NativeApi::Functions().Mapped.RadiationBordersCurrentLevel.In(
        subsystem);
    const std::int32_t current = *currentLevel;
    if (RadiationProtectionPolicy::ShouldSuppressDecrease(current, requestedLevel))
    {
        LOG_WARN("Replay: lower native radiation request suppressed current = %d, requested = %d",
            current, requestedLevel);
        return;
    }
    REPLAY_PERF_FORWARD(replayPerformanceScope, _original(subsystem, requestedLevel));
}
}
