/** Owns the sole native gameplay completion interception shared by all consumers. */
#pragma once

#include "plugin_interface.h"
#include "Native/NativeApi.h"
namespace SDK
{
    class ACrMegamachineMainEngine;
}

namespace Replay
{
    /** Installs and retires the shared forwarding boundary for local station completion. */
    class GameplayCompletionService final
    {
    public:
        /** Installs OnCompleted independently from optional presentation bindings. */
        static bool Initialize(IPluginSelf* self);

        /** Removes the one native hook before its callback code can be retired. */
        static void Shutdown();

    private:
        /** Forwards native completion once, preserving synchronous presentation context. */
        static void __fastcall OnCompletedDetour(SDK::ACrMegamachineMainEngine* station);

        static IPluginSelf* _self;
        static HookHandle _hook;
        static NativeApi::MainEngineCompletedFunction _original;
    };
}
