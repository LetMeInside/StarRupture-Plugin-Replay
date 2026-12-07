/** Declares the single hook owner for native door card validation. */
#pragma once

#include "Native/NativeApi.h"
#include "plugin_interface.h"

namespace SDK
{
    class ACrMegamachineDoor;
}

namespace Replay
{
/** Intercepts card validation once and dispatches registered progression policies. */
class KeycardInterception final
{
public:
    /** Installs the Client hook using the live loader interface, or succeeds on Server. */
    static bool Install(IPluginSelf* self);

    /** Removes the installed link before clearing the typed original. */
    static void Shutdown(IPluginSelf* self);

private:
#ifdef MODLOADER_CLIENT_BUILD
    /** Denies proven restricted access, otherwise forwards the original receiver and result. */
    static bool __fastcall HasRequiredCardDetour(SDK::ACrMegamachineDoor* door);

    static HookHandle _hook;
    static NativeApi::HasRequiredCardFunction _original;
#endif
};
}
