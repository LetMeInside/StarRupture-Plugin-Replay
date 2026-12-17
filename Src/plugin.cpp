/** Exposes Replay metadata and coordinates ModLoader initialization and retirement. */
#include "plugin.h"
#include "Native/NativeApi.h"
#include "Native/Fingerprints.h"
#include "plugin_helpers.h"
#include "Config/Config.h"
#include "Services/Facility/FacilityLifecycle.h"
#include "Services/Progression/KeycardInterception.h"
#include "Services/Progression/RadiationProtectionService.h"
#include "Services/Facility/FacilityEventBridge.h"
#include "Services/Facility/GameplayCompletionService.h"
#ifdef MODLOADER_CLIENT_BUILD
#include "Services/Presentation/CompletionPresentation.h"
#endif
#include "Services/GameplayAuthorityService.h"
#include "Services/Presentation/CompletionPresentationNetwork.h"
#include "Services/Diagnostics/DebugPerformanceInstrumentation.h"
#include "Facilities/FE1/FE1Finale.h"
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
static bool s_runtimeStarted = false;
static const PluginWireInfo s_pluginWireInfo = {
    Replay::CompletionPresentationWireId,
    nullptr
};

#ifndef MODLOADER_BUILD_TAG
#define MODLOADER_BUILD_TAG "1.0.0"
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
#ifdef _DEBUG
    Replay::DebugPerformanceInstrumentation::Start(self);
#endif
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::PluginLoadHooks);
    Replay::Fingerprints::Resolve(self, scanner, s_resolvedAddresses);
}

extern "C"
{
    __declspec(dllexport)
    PluginInfo* GetPluginInfo()
    {
#ifdef _DEBUG
        Replay::DebugPerformanceInstrumentation::Start(nullptr);
#endif
        REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::GetPluginInfo);
        return &s_pluginInfo;
    }

    __declspec(dllexport)
    const PluginWireInfo* GetPluginWireInfo()
    {
#ifdef _DEBUG
        Replay::DebugPerformanceInstrumentation::Start(nullptr);
#endif
        REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::GetPluginWireInfo);
        return &s_pluginWireInfo;
    }

    /** Validates required bindings and settings, then starts runtime services.
     * @param self ModLoader interfaces borrowed until plugin retirement.
     * @return True when runtime initialization succeeds.
     */
    __declspec(dllexport)
    bool PluginInit(IPluginSelf* self)
    {
#ifdef _DEBUG
        Replay::DebugPerformanceInstrumentation::Start(self);
#endif
        REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::PluginInit);
        REPLAY_PERF_FLUSH_AFTER_EXIT("plugin initialization");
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
            LOG_ERROR("Replay: initialization failed at stage: required native resolution, mapping, or ABI validation");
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
            LOG_ERROR("Replay: initialization failed at stage: native binding readiness");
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

        if (!Replay::GameplayAuthorityService::Initialize(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: gameplay authority service");
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!Replay::CompletionPresentationNetwork::Initialize(g_self))
        {
            LOG_WARN("Replay: authoritative completion presentation networking unavailable, native popup fallback remains active");
        }

        if (!Replay::FacilityLifecycle::InitializeRuntime(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: runtime interface initialization");
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::GameplayAuthorityService::Shutdown();
            Replay::CompletionPresentationNetwork::Shutdown();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!Replay::KeycardInterception::Install(Replay::FacilityLifecycle::RuntimeSelf()))
        {
            LOG_ERROR("Replay: initialization failed at stage: keycard hook installation");
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::GameplayAuthorityService::Shutdown();
            Replay::CompletionPresentationNetwork::Shutdown();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!Replay::FacilityEventBridge::Instance().Initialize(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: observer initialization");
            Replay::KeycardInterception::Shutdown(g_self);
            Replay::FacilityEventBridge::Instance().Shutdown();
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::GameplayAuthorityService::Shutdown();
            Replay::CompletionPresentationNetwork::Shutdown();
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
            Replay::CompletionPresentationNetwork::Shutdown();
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
            Replay::CompletionPresentationNetwork::Shutdown();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

        if (!Replay::GameplayCompletionService::InitializeFlowHooks(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: shared completion flow hooks");
            Replay::KeycardInterception::Shutdown(g_self);
            Replay::FE1VacancyOccupancyProvider::Shutdown();
            Replay::GameplayCompletionService::Shutdown();
#ifdef MODLOADER_CLIENT_BUILD
            Replay::CompletionPresentation::Shutdown();
#endif
            Replay::FacilityEventBridge::Instance().Shutdown();
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::GameplayAuthorityService::Shutdown();
            Replay::CompletionPresentationNetwork::Shutdown();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

#ifdef MODLOADER_CLIENT_BUILD
        if (!Replay::CompletionPresentation::Initialize(g_self))
        {
            LOG_WARN("Replay: optional Client completion presentation hooks unavailable, authoritative gameplay completion remains active");
        }
#endif

        if (!Replay::RadiationProtectionService::Initialize(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: required native radiation protection hook");
            Replay::KeycardInterception::Shutdown(g_self);
            Replay::FE1VacancyOccupancyProvider::Shutdown();
            Replay::GameplayCompletionService::Shutdown();
#ifdef MODLOADER_CLIENT_BUILD
            Replay::CompletionPresentation::Shutdown();
#endif
            Replay::FacilityEventBridge::Instance().Shutdown();
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::GameplayAuthorityService::Shutdown();
            Replay::CompletionPresentationNetwork::Shutdown();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }

#ifdef _DEBUG
        if (!Replay::FE1Finale::InitializeEventAlienSuppression(g_self))
        {
            LOG_ERROR("Replay: initialization failed at stage: Debug finale timeline hooks");
            Replay::RadiationProtectionService::Shutdown(g_self);
            Replay::FE1Finale::ShutdownEventAlienSuppression(g_self);
            Replay::KeycardInterception::Shutdown(g_self);
            Replay::FE1VacancyOccupancyProvider::Shutdown();
            Replay::GameplayCompletionService::Shutdown();
#ifdef MODLOADER_CLIENT_BUILD
            Replay::CompletionPresentation::Shutdown();
#endif
            Replay::FacilityEventBridge::Instance().Shutdown();
            Replay::FacilityLifecycle::ShutdownRuntime();
            Replay::GameplayAuthorityService::Shutdown();
            Replay::CompletionPresentationNetwork::Shutdown();
            Replay::NativeApi::Shutdown();
            g_self = nullptr;
            return false;
        }
#endif

        s_runtimeStarted = true;
        ReplayConfig::StartListening(g_self);
        LOG_INFO("Replay: initialization complete");
        return true;
    }

    /**
     * Retires started services before clearing native bindings and the borrowed loader interface.
     */
    __declspec(dllexport)
    void PluginShutdown()
    {
        REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::PluginShutdown);
        REPLAY_PERF_SHUTDOWN_AFTER_EXIT();
#ifdef _DEBUG
        LOG_INFO("Replay: PluginShutdown entered enabled = %s",
            ReplayConfig::IsEnabled() ? "yes" : "no");
#endif
        ReplayConfig::StopListening(g_self);
        if (s_runtimeStarted)
        {
            s_runtimeStarted = false;
            Replay::RadiationProtectionService::Shutdown(g_self);
#ifdef _DEBUG
            Replay::FE1Finale::ShutdownEventAlienSuppression(g_self);
#endif
            Replay::CompletionPresentationNetwork::Shutdown();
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
    }
}
