/** Declares Replay's unconditional hook for the native radiation setter. */
#pragma once

#include "Native/NativeApi.h"
#include "plugin_interface.h"

namespace SDK
{
    class UCrRadiationBordersSubsystem;
}

namespace Replay
{
/** Installs a world-independent monotonic guard on the native radiation setter. */
class RadiationProtectionService final
{
public:
    /** Installs the required native hook, failing startup if it cannot be retained. */
    static bool Initialize(IPluginSelf* self);

    /** Removes the hook before native bindings and loader interfaces are retired. */
    static void Shutdown(IPluginSelf* self);

private:
    /** Suppresses lower levels and otherwise forwards the original native arguments. */
    static void __fastcall SetRadiationLevelDetour(
        SDK::UCrRadiationBordersSubsystem* subsystem, std::int32_t requestedLevel);

    static HookHandle _hook;
    static NativeApi::SetRadiationLevelFunction _original;
};
}
