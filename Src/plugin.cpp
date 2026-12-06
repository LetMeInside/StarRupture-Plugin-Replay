#include "plugin.h"
#include "plugin_helpers.h"
#include "Config/Config.h"
#include "ReplayNativeBindings.h"
#include "ReplayObserver.h"
#include "ReplayCompletionPresentation.h"

IPluginSelf* g_self = nullptr;
IPluginSelf* GetSelf() { return g_self; }
static bool s_nativeBindingsReady = false;
#ifdef MODLOADER_CLIENT_BUILD
static bool s_completionPresentationBindingsReady = false;
#endif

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
    s_nativeBindingsReady = ReplayNativeBindings::ResolveRequiredBindings(self, scanner);
#ifdef MODLOADER_CLIENT_BUILD
    s_completionPresentationBindingsReady =
        ReplayCompletionPresentation::ResolveNativeBindings(self, scanner);
#endif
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
            LOG_ERROR("Replay: initialization failed at stage: plugin interfaces unavailable");
            ReplayNativeBindings::Shutdown();
            s_nativeBindingsReady = false;
            g_self = nullptr;
            return false;
        }

        if (!s_nativeBindingsReady)
        {
            LOG_ERROR("Replay: initialization failed at stage: native binding readiness");
            ReplayNativeBindings::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!ReplayNativeBindings::InitializeRuntime(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: runtime interface initialization");
            ReplayNativeBindings::Shutdown();
            s_nativeBindingsReady = false;
            g_self = nullptr;
            return false;
        }

        if (!ReplayConfig::Initialize(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: configuration initialization");
            ReplayNativeBindings::Shutdown();
            s_nativeBindingsReady = false;
            g_self = nullptr;
            return false;
        }

        if (!ReplayNativeBindings::InstallKeycardProgressionRestriction())
        {
            LOG_ERROR("Replay: initialization failed at stage: keycard hook installation");
            ReplayNativeBindings::Shutdown();
            s_nativeBindingsReady = false;
            g_self = nullptr;
            return false;
        }

        if (!ReplayObserver::Instance().Initialize(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: observer initialization");
            ReplayObserver::Instance().Shutdown();
            ReplayNativeBindings::Shutdown();
            s_nativeBindingsReady = false;
            g_self = nullptr;
            return false;
        }

#ifdef MODLOADER_CLIENT_BUILD
        if (s_completionPresentationBindingsReady)
        {
            if (!ReplayCompletionPresentation::Initialize(g_self))
            {
                LOG_WARN("Replay: optional completion presentation hooks unavailable; native popup text and image retained");
            }
        }
        else
        {
            LOG_WARN("Replay: optional completion presentation bindings unavailable; native popup text and image retained");
        }
#endif

        LOG_INFO("Replay: initialization complete");
        return true;
    }

    /**
     * Unregisters observer callbacks before releasing the plugin self pointer.
     */
    __declspec(dllexport)
    void PluginShutdown()
    {
        ReplayCompletionPresentation::Shutdown();
        ReplayObserver::Instance().Shutdown();
        ReplayNativeBindings::Shutdown();
        LOG_INFO("Replay: shutting down");
        s_nativeBindingsReady = false;
#ifdef MODLOADER_CLIENT_BUILD
        s_completionPresentationBindingsReady = false;
#endif
        g_self = nullptr;
    }
}
