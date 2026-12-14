/** Exposes Replay metadata and coordinates ModLoader initialization and retirement. */
#include "plugin.h"
#include "Native/NativeApi.h"
#include "Native/Fingerprints.h"
#include "plugin_helpers.h"
#include "Config/Config.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/Progression/KeycardInterception.h"
#include "Services/Facility/FacilityEventBridge.h"
#include "Services/Facility/GameplayCompletionService.h"
#ifdef MODLOADER_CLIENT_BUILD
#include "Services/Presentation/CompletionPresentation.h"
#endif
#include "Services/GameplayAuthorityService.h"
#include "Facilities/FE1/FE1VacancyOccupancyProvider.h"
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Engine_classes.hpp"
#include "MassSignals_classes.hpp"
#include "plugin_map.h"
#pragma pop_macro("max")
#pragma pop_macro("min")

IPluginSelf* g_self = nullptr;
IPluginSelf* GetSelf() { return g_self; }
static Replay::ResolvedAddresses s_resolvedAddresses{};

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
    "Revisit the Forgotten Engine with regenerated enemies, infection, loot and the original finale.",
    PLUGIN_DECLARED_INTERFACE,
    REPLAY_EXPORTS_TARGET,
    PLUGIN_GAME_BUILT_CL,
    PLUGIN_MAP_MIGRATED |
    PluginLoadSetting(PluginReload::MENU) |
    PluginUnloadSetting(PluginReload::MENU)
};

extern "C" __declspec(dllexport)
void OnPluginLoadHooks(IPluginSelf* self, IPluginHookScanner* scanner)
{
    Replay::Fingerprints::Resolve(self, scanner, s_resolvedAddresses);
}

extern "C"
{
    __declspec(dllexport)
    PluginInfo* GetPluginInfo()
    {
        return &s_pluginInfo;
    }

    /** Validates required bindings and settings, then starts runtime services when enabled.
     * @param self ModLoader interfaces borrowed until plugin retirement.
     * @return True when the enabled or disabled initialization path succeeds.
     */
    __declspec(dllexport)
    bool PluginInit(IPluginSelf* self)
    {
        if (!PluginSdkRuntime::Init(self ? self->hooks : nullptr))
        {
            Replay::Fingerprints::RetireLateFields();
            if (self && self->logger)
            {
                self->logger->Error(self, "Replay: initialization failed at stage: SDK globals");
            }
            s_resolvedAddresses = {};
            return false;
        }
        (void)PluginSdkRuntime::GetWorld();
        g_self = self;
        if (g_self == nullptr || g_self->hooks == nullptr)
        {
            LOG_ERROR("Replay: initialization failed at stage: plugin interfaces unavailable");
            s_resolvedAddresses = {};
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!s_resolvedAddresses.RequiredReady)
        {
#ifdef MODLOADER_SERVER_BUILD
            LOG_ERROR("Replay: Server admission failed at stage: required native resolution, mapping, or ABI validation");
#else
            LOG_ERROR("Replay: initialization failed at stage: required native resolution, mapping, or ABI validation");
#endif
            s_resolvedAddresses = {};
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

        const bool nativeBindingsReady = Replay::NativeApi::Initialize(s_resolvedAddresses);
        s_resolvedAddresses = {};
        if (!nativeBindingsReady)
        {
#ifdef MODLOADER_SERVER_BUILD
            LOG_ERROR("Replay: Server admission failed at stage: native binding or readiness validation");
#else
            LOG_ERROR("Replay: initialization failed at stage: native binding readiness");
#endif
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!ReplayConfig::Initialize(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: configuration initialization");
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

#ifdef MODLOADER_SERVER_BUILD
        LOG_INFO("Replay: Server native admission complete; field mappings, native bindings, and ABI validation passed; gameplay remains inactive");
        return true;
#else
        if (!ReplayConfig::IsEnabled())
        {
            LOG_INFO("Replay: disabled by configuration; gameplay and presentation services inactive");
            return true;
        }

        if (!Replay::GameplayAuthorityService::Initialize(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: gameplay authority service");
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!Replay::FacilityLifecycle::InitializeRuntime(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: runtime interface initialization");
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::GameplayAuthorityService::Shutdown();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!Replay::KeycardInterception::Install(Replay::FacilityLifecycle::RuntimeSelf()))
        {
            LOG_ERROR("Replay: initialization failed at stage: keycard hook installation");
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::GameplayAuthorityService::Shutdown();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!Replay::FacilityEventBridge::Instance().Initialize(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: observer initialization");
            Replay::FacilityEventBridge::Instance().Shutdown();
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::GameplayAuthorityService::Shutdown();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!Replay::GameplayCompletionService::Initialize(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: authoritative gameplay completion hook");
            Replay::KeycardInterception::Shutdown(g_self);
            Replay::FE1VacancyOccupancyProvider::Shutdown();
            Replay::GameplayCompletionService::Shutdown();
#ifdef MODLOADER_CLIENT_BUILD
            Replay::CompletionPresentation::Shutdown();
#endif
            Replay::FacilityEventBridge::Instance().Shutdown();
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::GameplayAuthorityService::Shutdown();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!Replay::FE1VacancyOccupancyProvider::Initialize(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: authoritative occupancy and gameplay clock");
            Replay::KeycardInterception::Shutdown(g_self);
            Replay::GameplayCompletionService::Shutdown();
#ifdef MODLOADER_CLIENT_BUILD
            Replay::CompletionPresentation::Shutdown();
#endif
            Replay::FacilityEventBridge::Instance().Shutdown();
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::GameplayAuthorityService::Shutdown();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

#ifdef MODLOADER_CLIENT_BUILD
        if (!Replay::CompletionPresentation::Initialize(g_self))
        {
            LOG_WARN("Replay: optional Client completion presentation hooks unavailable; authoritative gameplay completion remains active");
        }
#endif

        LOG_INFO("Replay: initialization complete");
        return true;
#endif
    }

    /**
     * Retires started services before clearing native bindings and the borrowed loader interface.
     */
    __declspec(dllexport)
    void PluginShutdown()
    {
#ifdef MODLOADER_SERVER_BUILD
        // Temporary admission-only boundary; remove when Server gameplay is activated in 7B.4B.
        Replay::NativeApi::Shutdown();
        s_resolvedAddresses = {};
        LOG_INFO("Replay: Server admission state retired; gameplay remained inactive");
        g_self = nullptr;
#else
#ifdef _DEBUG
        LOG_INFO("Replay: PluginShutdown entered enabled=%s",
            ReplayConfig::IsEnabled() ? "yes" : "no");
#endif
        if (ReplayConfig::IsEnabled())
        {
            Replay::FE1VacancyOccupancyProvider::Shutdown();
#ifdef _DEBUG
            LOG_INFO("Replay: PluginShutdown vacancy occupancy unregister returned");
#endif
            Replay::GameplayCompletionService::Shutdown();
#ifdef _DEBUG
            LOG_INFO("Replay: PluginShutdown gameplay completion shutdown returned");
#endif
#ifdef MODLOADER_CLIENT_BUILD
            Replay::CompletionPresentation::Shutdown();
#ifdef _DEBUG
            LOG_INFO("Replay: PluginShutdown completion presentation shutdown returned");
#endif
#endif
            Replay::FacilityEventBridge::Instance().Shutdown();
#ifdef _DEBUG
            LOG_INFO("Replay: PluginShutdown facility event unregistration returned");
#endif
            Replay::FacilityLifecycle::ShutdownRuntime();
#ifdef _DEBUG
            LOG_INFO("Replay: PluginShutdown facility lifecycle shutdown returned");
#endif
            Replay::GameplayAuthorityService::Shutdown();
#ifdef _DEBUG
            LOG_INFO("Replay: PluginShutdown gameplay authority shutdown returned");
#endif
        }
        Replay::NativeApi::Shutdown();
#ifdef _DEBUG
        LOG_INFO("Replay: PluginShutdown native bindings cleared");
#endif
        s_resolvedAddresses = {};
#ifdef _DEBUG
        LOG_INFO("Replay: PluginShutdown cleanup sequence completed");
#endif
        LOG_INFO("Replay: shutting down");
        g_self = nullptr;
#endif
    }
}
