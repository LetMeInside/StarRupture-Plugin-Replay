/** Synchronizes the current authoritative FE1 playthrough classification. */
#include "CompletionPresentationNetwork.h"
#include "Config/Config.h"
#include "Services/Diagnostics/DebugPerformanceInstrumentation.h"

#include "Services/GameplayAuthorityService.h"
#include "plugin_helpers.h"

#include <chrono>
#include <cstring>
#ifdef MODLOADER_CLIENT_BUILD
#include <atomic>
#endif

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
namespace
{
constexpr char StatePacketTypeTag[] = "Replay.PlaythroughState.v3";

IPluginSelf* g_self = nullptr;
SDK::UWorld* g_world = nullptr;
GameplayAuthorityMode g_mode = GameplayAuthorityMode::Unknown;
CompletionMessageClassification g_authoritativeClassification =
    CompletionMessageClassification::Unknown;
std::uint64_t g_authoritativeSessionId = 0;
std::uint64_t g_authoritativeRevision = 0;
std::uint64_t g_nextSessionId = 0;
bool g_active = false;
bool g_authorityCallbackRegistered = false;
bool g_clientMessageHandlerRegistered = false;
bool g_clientReadyCallbackRegistered = false;

#ifdef MODLOADER_CLIENT_BUILD
CompletionMessageClassification g_remoteClassification =
    CompletionMessageClassification::Unknown;
std::uint64_t g_remoteSessionId = 0;
std::uint64_t g_remoteRevision = 0;
bool g_clientServerReady = false;
bool g_observedServerReady = false;
PlaythroughStatePacket g_preReadyState{};
bool g_hasPreReadyState = false;
WidgetHandle g_regenerationNoticeWidget = nullptr;
std::atomic<std::int64_t> g_noticeUntilMs{0};
bool g_noticeWidgetVisible = false;

std::int64_t NoticeClockMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

void RenderRegenerationNotice(IModLoaderImGui* ui)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::RenderRegenerationNotice);
    if (ReplayConfig::IsEnabled() && ui != nullptr && NoticeClockMs() < g_noticeUntilMs.load())
    {
        ui->TextColored(0.90f, 0.94f, 1.0f, 1.0f,
            "The Forgotten Engine has been reinfested by Vermin.");
    }
}

void ShowRegenerationNotice()
{
    if (!ReplayConfig::IsEnabled())
    {
        return;
    }
    if (g_regenerationNoticeWidget == nullptr)
    {
        LOG_WARN("Replay: FE1 regeneration notice unavailable, local UI widget was not registered");
        return;
    }
    g_noticeUntilMs.store(NoticeClockMs() + 8000);
    LOG_INFO("Replay: showing local FE1 regeneration notice for 8 seconds");
}

void UpdateRegenerationNoticeWidget()
{
    if (g_regenerationNoticeWidget == nullptr || g_self == nullptr || g_self->hooks == nullptr
        || g_self->hooks->UI == nullptr || g_self->hooks->UI->SetWidgetVisible == nullptr)
    {
        return;
    }
    const bool visible = ReplayConfig::IsEnabled() && g_active && NoticeClockMs() < g_noticeUntilMs.load();
    if (visible != g_noticeWidgetVisible)
    {
        g_self->hooks->UI->SetWidgetVisible(g_regenerationNoticeWidget, visible);
        g_noticeWidgetVisible = visible;
    }
}
#endif

const char* ModeName(GameplayAuthorityMode mode)
{
    switch (mode)
    {
    case GameplayAuthorityMode::Standalone: return "Standalone";
    case GameplayAuthorityMode::ListenServer: return "ListenServer";
    case GameplayAuthorityMode::Client: return "Client";
    case GameplayAuthorityMode::DedicatedServer: return "DedicatedServer";
    default: return "Unknown";
    }
}

const char* ClassificationName(CompletionMessageClassification classification)
{
    switch (classification)
    {
    case CompletionMessageClassification::FirstPlaythrough: return "FirstPlaythrough";
    case CompletionMessageClassification::SubsequentPlaythrough: return "SubsequentPlaythrough";
    default: return "Unknown";
    }
}

bool IsSupportedMode(GameplayAuthorityMode mode)
{
    return mode == GameplayAuthorityMode::Standalone
        || mode == GameplayAuthorityMode::ListenServer
        || mode == GameplayAuthorityMode::DedicatedServer
        || mode == GameplayAuthorityMode::Client;
}

bool IsAuthoritativeMode(GameplayAuthorityMode mode)
{
    return mode == GameplayAuthorityMode::Standalone
        || mode == GameplayAuthorityMode::ListenServer
        || mode == GameplayAuthorityMode::DedicatedServer;
}

PlaythroughStatePacket CurrentPacket(
    PlaythroughStateUpdate update = PlaythroughStateUpdate::Snapshot)
{
    PlaythroughStatePacket packet{};
    packet.Update = update;
    packet.Classification = ReplayConfig::IsEnabled() ? g_authoritativeClassification
        : CompletionMessageClassification::Unknown;
    packet.SessionId = g_authoritativeSessionId;
    packet.Revision = g_authoritativeRevision;
    return packet;
}

bool SendToController(void* controller, const PlaythroughStatePacket& packet)
{
    if (g_self == nullptr || g_self->hooks == nullptr || g_self->hooks->Network == nullptr
        || g_self->hooks->Network->SendPacketToClient == nullptr || controller == nullptr)
    {
        return false;
    }

    g_self->hooks->Network->SendPacketToClient(controller, g_self, StatePacketTypeTag,
        reinterpret_cast<const std::uint8_t*>(&packet), sizeof(packet));
    return true;
}

void SendCurrentStateToReadyClient(void* controller)
{
    if (!g_active || !IsAuthoritativeMode(g_mode) || g_mode == GameplayAuthorityMode::Standalone
        || g_world == nullptr || controller == nullptr || g_self == nullptr
        || g_self->hooks == nullptr || g_self->hooks->Network == nullptr
        || g_self->hooks->Network->IsClientReady == nullptr
        || !g_self->hooks->Network->IsClientReady(controller, g_self)
        || GameplayAuthorityService::ActorOwningWorld(
            static_cast<SDK::AActor*>(controller)) != g_world)
    {
        return;
    }

    const PlaythroughStatePacket packet = CurrentPacket();
    if (!SendToController(controller, packet))
    {
        LOG_WARN("Replay: FE1 playthrough state could not be sent to a compatible ready Client");
        return;
    }

    LOG_INFO("Replay: FE1 playthrough state sent to joining Client classification = %s, revision = %llu",
        ClassificationName(packet.Classification),
        static_cast<unsigned long long>(packet.Revision));
}

void OnClientReady(void* controller)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::NetworkClientReady);
    SendCurrentStateToReadyClient(controller);
}

#ifdef MODLOADER_CLIENT_BUILD
void ResetRemoteState()
{
    g_remoteClassification = CompletionMessageClassification::Unknown;
    g_remoteSessionId = 0;
    g_remoteRevision = 0;
    g_preReadyState = {};
    g_hasPreReadyState = false;
    g_noticeUntilMs.store(0);
}

void ApplyRemoteState(const PlaythroughStatePacket& packet, bool allowNotice = true)
{
    if (!IsValidPlaythroughStatePacket(packet))
    {
        LOG_WARN("Replay: rejected invalid FE1 playthrough state packet");
        return;
    }

    const bool showNotice = allowNotice && ShouldShowRegenerationNotice(
        packet, g_remoteSessionId, g_remoteRevision);
    if (packet.SessionId != g_remoteSessionId)
    {
        if (g_remoteSessionId != 0 && packet.SessionId < g_remoteSessionId)
        {
            LOG_INFO("Replay: ignored stale FE1 playthrough session snapshot session = %llu, currentSession = %llu",
                static_cast<unsigned long long>(packet.SessionId),
                static_cast<unsigned long long>(g_remoteSessionId));
            return;
        }
        g_remoteSessionId = packet.SessionId;
        g_remoteRevision = 0;
        g_remoteClassification = CompletionMessageClassification::Unknown;
    }
    if (packet.Revision <= g_remoteRevision)
    {
        LOG_INFO("Replay: ignored stale or duplicate FE1 playthrough state session = %llu, revision = %llu",
            static_cast<unsigned long long>(packet.SessionId),
            static_cast<unsigned long long>(packet.Revision));
        return;
    }

    const CompletionMessageClassification previous = g_remoteClassification;
    g_remoteRevision = packet.Revision;
    g_remoteClassification = packet.Classification;
    if (packet.Classification == CompletionMessageClassification::Unknown)
    {
        g_noticeUntilMs.store(0);
    }
    if (showNotice)
    {
        ShowRegenerationNotice();
    }
#ifdef _DEBUG
    LOG_INFO("Replay: FE1 playthrough state synchronized session = %llu, revision = %llu, previous = %s, current = %s",
        static_cast<unsigned long long>(packet.SessionId),
        static_cast<unsigned long long>(packet.Revision),
        ClassificationName(previous), ClassificationName(packet.Classification));
#else
    if (previous != packet.Classification)
    {
        LOG_INFO("Replay: FE1 playthrough state changed to %s",
            ClassificationName(packet.Classification));
    }
#endif
}

void OnServerMessage(const char* pluginName, const char* typeTag,
    const std::uint8_t* data, std::size_t size)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::NetworkMessageReceived);
    if (g_self == nullptr || (g_active && g_mode != GameplayAuthorityMode::Client)
        || pluginName == nullptr || std::strcmp(pluginName, "Replay") != 0
        || typeTag == nullptr || std::strcmp(typeTag, StatePacketTypeTag) != 0
        || data == nullptr || size != sizeof(PlaythroughStatePacket))
    {
        return;
    }

    PlaythroughStatePacket packet{};
    std::memcpy(&packet, data, sizeof(packet));
    if (!IsValidPlaythroughStatePacket(packet))
    {
        LOG_WARN("Replay: discarded malformed or incompatible FE1 playthrough state packet");
        return;
    }

    if (!g_active || !g_clientServerReady)
    {
        if (g_hasPreReadyState
            && (packet.SessionId < g_preReadyState.SessionId
                || (packet.SessionId == g_preReadyState.SessionId
                    && packet.Revision <= g_preReadyState.Revision)))
        {
#ifdef _DEBUG
            LOG_INFO("Replay: ignored stale pre ready FE1 state snapshot session = %llu, revision = %llu",
                static_cast<unsigned long long>(packet.SessionId),
                static_cast<unsigned long long>(packet.Revision));
#endif
            return;
        }
        g_preReadyState = packet;
        g_hasPreReadyState = true;
#ifdef _DEBUG
        LOG_INFO("Replay: FE1 state snapshot buffered until ModLoader server ready callback session = %llu, revision = %llu",
            static_cast<unsigned long long>(packet.SessionId),
            static_cast<unsigned long long>(packet.Revision));
#endif
        return;
    }
    ApplyRemoteState(packet);
}

void OnServerReady(const char* serverBuildTag)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::NetworkServerReady);
    if (!g_active || g_mode != GameplayAuthorityMode::Client)
    {
        return;
    }

    const bool hasPreReadyState = g_hasPreReadyState;
    const PlaythroughStatePacket preReadyState = g_preReadyState;
    g_remoteClassification = CompletionMessageClassification::Unknown;
    g_remoteSessionId = 0;
    g_remoteRevision = 0;
    g_preReadyState = {};
    g_hasPreReadyState = false;
    g_noticeUntilMs.store(0);
    g_clientServerReady = true;
    g_observedServerReady = true;
    LOG_INFO("Replay: compatible FE1 presentation authority ready buildTag = %s",
        serverBuildTag != nullptr ? serverBuildTag : "<null>");

    if (hasPreReadyState)
    {
        ApplyRemoteState(preReadyState, false);
    }
}
#endif
}

bool CompletionPresentationNetwork::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Network == nullptr)
    {
        LOG_WARN("Replay: playthrough state networking unavailable, remote Clients will retain native popup text");
        return false;
    }
    g_self = self;

#ifdef MODLOADER_CLIENT_BUILD
    if (self->hooks->Network->RegisterMessageHandler == nullptr
        || self->hooks->Network->UnregisterMessageHandler == nullptr)
    {
        LOG_WARN("Replay: Client playthrough state receiver API unavailable");
        g_self = nullptr;
        return false;
    }
    self->hooks->Network->RegisterMessageHandler(self, StatePacketTypeTag, &OnServerMessage);
    g_clientMessageHandlerRegistered = true;
    if (self->hooks->UI != nullptr && self->hooks->UI->RegisterWidget != nullptr
        && self->hooks->UI->UnregisterWidget != nullptr && self->hooks->UI->SetWidgetVisible != nullptr)
    {
        static const PluginWindowHints hints = {
            440.0f, 42.0f, 32.0f, 90.0f, 0.0f, 0.0f, 0, 0,
            PluginWindowFlags_NoTitleBar | PluginWindowFlags_NoResize | PluginWindowFlags_NoMove
                | PluginWindowFlags_NoScrollbar | PluginWindowFlags_NoSavedSettings
                | PluginWindowFlags_NoMouseInputs
        };
        static const PluginWidgetDesc widget = {
            "Replay FE1 regeneration notice", &RenderRegenerationNotice, &hints
        };
        g_regenerationNoticeWidget = self->hooks->UI->RegisterWidget(&widget);
        if (g_regenerationNoticeWidget != nullptr)
        {
            self->hooks->UI->SetWidgetVisible(g_regenerationNoticeWidget, false);
        }
    }
    if (g_regenerationNoticeWidget == nullptr)
    {
        LOG_WARN("Replay: FE1 regeneration notice UI unavailable");
    }
#endif
    return true;
}

bool CompletionPresentationNetwork::BeginSession(SDK::UWorld* world,
    GameplayAuthorityMode mode, CompletionMessageClassification initialClassification)
{
    if (g_self == nullptr || world == nullptr || !IsSupportedMode(mode))
    {
        return false;
    }
    if (g_active && g_world == world && g_mode == mode)
    {
        return true;
    }
    if (g_active)
    {
        EndSession(g_world);
    }

    g_world = world;
    g_mode = mode;
    g_active = true;

    if (IsAuthoritativeMode(mode))
    {
        const auto sessionClock = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        const std::uint64_t clockIdentity = sessionClock > 0
            ? static_cast<std::uint64_t>(sessionClock) : 1;
        if (clockIdentity > g_nextSessionId)
        {
            g_nextSessionId = clockIdentity;
        }
        else if (++g_nextSessionId == 0)
        {
            ++g_nextSessionId;
        }
        g_authoritativeSessionId = g_nextSessionId;
        g_authoritativeRevision = 1;
        g_authoritativeClassification = initialClassification;

        if (mode == GameplayAuthorityMode::Standalone)
        {
            LOG_INFO("Replay: FE1 playthrough state active locally mode = Standalone, classification = %s",
                ClassificationName(g_authoritativeClassification));
            return true;
        }

        if (g_self->hooks->Network->RegisterClientReadyCallback == nullptr
            || g_self->hooks->Network->UnregisterClientReadyCallback == nullptr
            || g_self->hooks->Network->SendPacketToClient == nullptr
            || g_self->hooks->Network->SendPacketToAllClients == nullptr)
        {
            LOG_WARN("Replay: authority playthrough state callbacks unavailable, local presentation remains active");
            return false;
        }
        g_self->hooks->Network->RegisterClientReadyCallback(g_self, &OnClientReady);
        g_authorityCallbackRegistered = true;
        const PlaythroughStatePacket initialState = CurrentPacket();
        g_self->hooks->Network->SendPacketToAllClients(g_self, StatePacketTypeTag,
            reinterpret_cast<const std::uint8_t*>(&initialState), sizeof(initialState));
        LOG_INFO("Replay: FE1 playthrough state authority active mode = %s, classification = %s, session = %llu",
            ModeName(mode), ClassificationName(g_authoritativeClassification),
            static_cast<unsigned long long>(g_authoritativeSessionId));
        return true;
    }

#ifdef MODLOADER_CLIENT_BUILD
    g_remoteClassification = CompletionMessageClassification::Unknown;
    g_remoteSessionId = 0;
    g_remoteRevision = 0;
    g_clientServerReady = false;
    if (g_self->hooks->Network->RegisterServerReadyCallback == nullptr
        || g_self->hooks->Network->UnregisterServerReadyCallback == nullptr
        || g_self->hooks->Network->IsServerReady == nullptr)
    {
        LOG_WARN("Replay: Client server ready state callback unavailable, FE1 presentation remains native until state is qualified");
        return false;
    }
    g_self->hooks->Network->RegisterServerReadyCallback(g_self, &OnServerReady);
    g_clientReadyCallbackRegistered = true;
    LOG_INFO("Replay: FE1 playthrough state Client session active, awaiting authoritative snapshot");
    return true;
#else
    g_active = false;
    g_world = nullptr;
    g_mode = GameplayAuthorityMode::Unknown;
    return false;
#endif
}

void CompletionPresentationNetwork::EndSession(SDK::UWorld* world)
{
    if (!g_active || (world != nullptr && world != g_world))
    {
        return;
    }

    if (IsAuthoritativeMode(g_mode) && g_mode != GameplayAuthorityMode::Standalone
        && g_authoritativeSessionId != 0 && g_self != nullptr && g_self->hooks != nullptr
        && g_self->hooks->Network != nullptr
        && g_self->hooks->Network->SendPacketToAllClients != nullptr)
    {
        g_authoritativeClassification = CompletionMessageClassification::Unknown;
        g_authoritativeRevision = NextPlaythroughStateRevision(g_authoritativeRevision);
        const PlaythroughStatePacket finalState = CurrentPacket(PlaythroughStateUpdate::Classification);
        g_self->hooks->Network->SendPacketToAllClients(g_self, StatePacketTypeTag,
            reinterpret_cast<const std::uint8_t*>(&finalState), sizeof(finalState));
        LOG_INFO("Replay: FE1 playthrough state cleared for retiring authority world");
    }

    if (g_authorityCallbackRegistered && g_self != nullptr && g_self->hooks != nullptr
        && g_self->hooks->Network != nullptr
        && g_self->hooks->Network->UnregisterClientReadyCallback != nullptr)
    {
        g_self->hooks->Network->UnregisterClientReadyCallback(g_self, &OnClientReady);
    }
#ifdef MODLOADER_CLIENT_BUILD
    if (g_clientReadyCallbackRegistered && g_self != nullptr && g_self->hooks != nullptr
        && g_self->hooks->Network != nullptr
        && g_self->hooks->Network->UnregisterServerReadyCallback != nullptr)
    {
        g_self->hooks->Network->UnregisterServerReadyCallback(g_self, &OnServerReady);
    }
    ResetRemoteState();
    g_clientServerReady = false;
    g_observedServerReady = false;
#endif
    g_authorityCallbackRegistered = false;
    g_clientReadyCallbackRegistered = false;
    g_authoritativeClassification = CompletionMessageClassification::Unknown;
    g_authoritativeSessionId = 0;
    g_authoritativeRevision = 0;
    g_active = false;
    g_world = nullptr;
    g_mode = GameplayAuthorityMode::Unknown;
#ifdef MODLOADER_CLIENT_BUILD
    g_noticeUntilMs.store(0);
    UpdateRegenerationNoticeWidget();
#endif
}

void CompletionPresentationNetwork::ObserveConnectionState(
    SDK::UWorld* world, GameplayAuthorityMode mode)
{
#ifdef MODLOADER_CLIENT_BUILD
    UpdateRegenerationNoticeWidget();
    if (g_self == nullptr || g_self->hooks == nullptr || g_self->hooks->Network == nullptr
        || g_self->hooks->Network->IsServerReady == nullptr)
    {
        return;
    }
    const bool serverReady = g_self->hooks->Network->IsServerReady();
    if (g_observedServerReady && !serverReady)
    {
        const bool hadState = g_remoteSessionId != 0
            || g_hasPreReadyState;
        ResetRemoteState();
        g_clientServerReady = false;
        if (hadState)
        {
            LOG_INFO("Replay: FE1 playthrough state cleared after server session ended");
        }
    }
    g_observedServerReady = serverReady;
    (void)world;
    (void)mode;
#else
    (void)world;
    (void)mode;
#endif
}

CompletionMessageClassification CompletionPresentationNetwork::ReadClassification(
    SDK::UWorld* world, GameplayAuthorityMode mode)
{
    if (!ReplayConfig::IsEnabled() || !g_active || world == nullptr || world != g_world || mode != g_mode)
    {
        return CompletionMessageClassification::Unknown;
    }
    if (IsAuthoritativeMode(mode))
    {
        return g_authoritativeClassification;
    }
#ifdef MODLOADER_CLIENT_BUILD
    if (mode == GameplayAuthorityMode::Client && g_clientServerReady && g_self != nullptr
        && g_self->hooks != nullptr && g_self->hooks->Network != nullptr
        && g_self->hooks->Network->IsServerReady != nullptr
        && g_self->hooks->Network->IsServerReady())
    {
        return g_remoteClassification;
    }
#endif
    return CompletionMessageClassification::Unknown;
}

/** Sends the current availability without changing the tracked playthrough or session. */
void CompletionPresentationNetwork::PublishConfigurationState(SDK::UWorld* world,
    CompletionMessageClassification currentClassification)
{
#ifdef MODLOADER_CLIENT_BUILD
    if (!ReplayConfig::IsEnabled())
    {
        g_noticeUntilMs.store(0);
        UpdateRegenerationNoticeWidget();
    }
#endif
    if (!g_active || world == nullptr || world != g_world || !IsAuthoritativeMode(g_mode))
    {
        return;
    }
    if (ReplayConfig::IsEnabled() && IsQualifiedPlaythroughClassification(currentClassification))
    {
        g_authoritativeClassification = currentClassification;
    }
    g_authoritativeRevision = NextPlaythroughStateRevision(g_authoritativeRevision);
    const PlaythroughStatePacket packet = CurrentPacket(PlaythroughStateUpdate::Classification);
    if (g_mode != GameplayAuthorityMode::Standalone && g_self != nullptr && g_self->hooks != nullptr
        && g_self->hooks->Network != nullptr && g_self->hooks->Network->SendPacketToAllClients != nullptr)
    {
        g_self->hooks->Network->SendPacketToAllClients(g_self, StatePacketTypeTag,
            reinterpret_cast<const std::uint8_t*>(&packet), sizeof(packet));
    }
}

bool CompletionPresentationNetwork::SetAuthoritativeClassification(SDK::UWorld* world,
    CompletionMessageClassification classification)
{
    if (!g_active || world == nullptr || world != g_world || !IsAuthoritativeMode(g_mode)
        || (classification != CompletionMessageClassification::Unknown
            && classification != CompletionMessageClassification::FirstPlaythrough
            && classification != CompletionMessageClassification::SubsequentPlaythrough))
    {
        return false;
    }
    if (!ShouldPublishPlaythroughClassification(g_authoritativeClassification, classification))
    {
        return true;
    }

    g_authoritativeClassification = classification;
    g_authoritativeRevision = NextPlaythroughStateRevision(g_authoritativeRevision);

    const PlaythroughStatePacket packet = CurrentPacket(PlaythroughStateUpdate::Classification);
    if (g_mode != GameplayAuthorityMode::Standalone && g_self != nullptr
        && g_self->hooks != nullptr && g_self->hooks->Network != nullptr
        && g_self->hooks->Network->SendPacketToAllClients != nullptr)
    {
        g_self->hooks->Network->SendPacketToAllClients(g_self, StatePacketTypeTag,
            reinterpret_cast<const std::uint8_t*>(&packet), sizeof(packet));
    }
    LOG_INFO("Replay: authoritative FE1 playthrough classification changed to %s revision = %llu",
        ClassificationName(classification),
        static_cast<unsigned long long>(g_authoritativeRevision));
    return true;
}

bool CompletionPresentationNetwork::PublishSuccessfulRegeneration(SDK::UWorld* world)
{
    if (!g_active || world == nullptr || world != g_world || !IsAuthoritativeMode(g_mode))
    {
        return false;
    }

    g_authoritativeClassification = CompletionMessageClassification::SubsequentPlaythrough;
    g_authoritativeRevision = NextPlaythroughStateRevision(g_authoritativeRevision);
    const PlaythroughStatePacket packet = CurrentPacket(ReplayConfig::IsEnabled()
        ? PlaythroughStateUpdate::Regeneration : PlaythroughStateUpdate::Classification);
    if (g_mode != GameplayAuthorityMode::Standalone && g_self != nullptr && g_self->hooks != nullptr
        && g_self->hooks->Network != nullptr && g_self->hooks->Network->SendPacketToAllClients != nullptr)
    {
        // The loader excludes the listen host and incompatible clients from broadcasts.
        g_self->hooks->Network->SendPacketToAllClients(g_self, StatePacketTypeTag,
            reinterpret_cast<const std::uint8_t*>(&packet), sizeof(packet));
    }
#ifdef MODLOADER_CLIENT_BUILD
    if (g_mode == GameplayAuthorityMode::Standalone || g_mode == GameplayAuthorityMode::ListenServer)
    {
        ShowRegenerationNotice();
    }
#endif
    LOG_INFO("Replay: confirmed FE1 regeneration published revision = %llu, mode = %s",
        static_cast<unsigned long long>(packet.Revision), ModeName(g_mode));
    return true;
}

void CompletionPresentationNetwork::Shutdown()
{
    EndSession(nullptr);
#ifdef MODLOADER_CLIENT_BUILD
    if (g_regenerationNoticeWidget != nullptr && g_self != nullptr && g_self->hooks != nullptr
        && g_self->hooks->UI != nullptr && g_self->hooks->UI->UnregisterWidget != nullptr)
    {
        g_self->hooks->UI->UnregisterWidget(g_regenerationNoticeWidget);
    }
    g_regenerationNoticeWidget = nullptr;
    g_noticeWidgetVisible = false;
    if (g_clientMessageHandlerRegistered && g_self != nullptr && g_self->hooks != nullptr
        && g_self->hooks->Network != nullptr
        && g_self->hooks->Network->UnregisterMessageHandler != nullptr)
    {
        g_self->hooks->Network->UnregisterMessageHandler(g_self, StatePacketTypeTag,
            &OnServerMessage);
    }
    g_clientMessageHandlerRegistered = false;
    ResetRemoteState();
#endif
    g_self = nullptr;
}
}
