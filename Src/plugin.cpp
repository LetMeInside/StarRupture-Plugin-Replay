#include "plugin.h"
#include "plugin_helpers.h"
#include "Config/Config.h"
#include "ReplayNativeBindings.h"
#include "ReplayObserver.h"

IPluginSelf* g_self = nullptr;
IPluginSelf* GetSelf() { return g_self; }

#ifndef MODLOADER_BUILD_TAG
#define MODLOADER_BUILD_TAG "0.1.0"
#endif

#ifdef MODLOADER_SERVER_BUILD
#define REPLAY_EXPORTS_TARGET PLUGIN_TARGET_SERVER
#else
#define REPLAY_EXPORTS_TARGET PLUGIN_TARGET_CLIENT
#endif

static PluginInfo s_pluginInfo = {
    "Replay",
    MODLOADER_BUILD_TAG,
    "Kian369",
    "Controlled Forgotten Engine spawner and finale replay proof; use only with a disposable copy of a completed save",
    PLUGIN_DECLARED_INTERFACE,
    REPLAY_EXPORTS_TARGET,
    PLUGIN_GAME_BUILT_CL,
    0
};

extern "C" __declspec(dllexport)
void OnPluginLoadHooks(IPluginSelf* self, IPluginHookScanner* scanner)
{
    ReplayNativeBindings::ResolveRequiredBindings(self, scanner);
}

extern "C"
{
    __declspec(dllexport)
    PluginInfo* GetPluginInfo()
    {
        return &s_pluginInfo;
    }

    /** Initializes runtime bindings before configuration and lifecycle callbacks. */
    __declspec(dllexport)
    bool PluginInit(IPluginSelf* self)
    {
        g_self = self;
        if (g_self == nullptr || g_self->hooks == nullptr)
        {
            ReplayNativeBindings::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!ReplayNativeBindings::InitializeRuntime(g_self))
        {
            ReplayNativeBindings::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!ReplayConfig::Initialize(g_self))
        {
            ReplayNativeBindings::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!ReplayObserver::Instance().Initialize(g_self))
        {
            ReplayObserver::Instance().Shutdown();
            ReplayNativeBindings::Shutdown();
            g_self = nullptr;
            return false;
        }

        LOG_INFO("Replay: initialization complete");
        return true;
    }

    /**
     * Unregisters observer callbacks before releasing the plugin self pointer.
     */
    __declspec(dllexport)
    void PluginShutdown()
    {
        ReplayObserver::Instance().Shutdown();
        ReplayNativeBindings::Shutdown();
        LOG_INFO("Replay: shutting down");
        g_self = nullptr;
    }
}
