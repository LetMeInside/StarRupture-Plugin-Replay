/** Defines Replay's configuration schema and reads persistent plugin settings. */
#include "Config.h"
#include "plugin_helpers.h"
#include "Services/Diagnostics/DebugPerformanceInstrumentation.h"
#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>

namespace
{
    static const ConfigEntry CONFIG_ENTRIES[] =
    {
        {
            "General",
            "Enabled",
            ConfigValueType::Boolean,
            "true",
            "Enable or disable Replay"
        },
#ifdef _DEBUG
        {
            "Debug",
            "DisableCommonAliens",
            ConfigValueType::Boolean,
            "false",
            "Suppress non finale aliens inside Forgotten Engine facilities when they load"
        },
        {
            "Debug",
            "DisableEventAliens",
            ConfigValueType::Boolean,
            "false",
            "Suppress Forgotten Engine finale wave enemies while retaining native wave timelines"
        },
        {
            "Debug",
            "DisableDoorResets",
            ConfigValueType::Boolean,
            "false",
            "Skip facility door regeneration, Red Keycard restrictions, and player recovery from restricted areas"
        },
        {
            "Debug",
            ReplayConfig::ShortRegenerationCooldownKey,
            ConfigValueType::Boolean,
            "false",
            "Use a 60-second gameplay cooldown between facility regenerations"
        },
#endif
    };

    static const ConfigSchema SCHEMA =
    {
        CONFIG_ENTRIES,
        sizeof(CONFIG_ENTRIES) / sizeof(CONFIG_ENTRIES[0])
    };

    std::atomic<bool> g_enabled{ ReplayConfig::DefaultEnabled };
    std::mutex g_configMutex;
    std::chrono::steady_clock::time_point g_readAfter{};
    bool g_gameThreadEnabled = ReplayConfig::DefaultEnabled;
    bool g_callbackChanged = false;
    bool g_listening = false;

}

/** Applies a client UI edit immediately and lets the loader finish writing its INI. */
void ReplayConfig::OnConfigChanged(const char* section, const char* key, const char* value)
{
    REPLAY_PERF_SCOPE(Replay::DebugPerformanceInstrumentation::EntryPoint::ConfigChanged);
    if (section == nullptr || key == nullptr || value == nullptr
        || std::strcmp(section, "General") != 0 || std::strcmp(key, "Enabled") != 0)
    {
        return;
    }

    std::lock_guard<std::mutex> lock(g_configMutex);
    const bool enabled = _stricmp(value, "true") == 0 || _stricmp(value, "yes") == 0
        || std::strcmp(value, "1") == 0;
    const bool previous = g_enabled.exchange(enabled);
    g_callbackChanged = g_callbackChanged || enabled != previous;
    // The loader can retain the previous disk value in its 500 ms read cache.
    g_readAfter = std::chrono::steady_clock::now() + std::chrono::seconds(1);
}

/** Initializes and validates Replay settings, including legacy Debug config migration.
 * @param self Plugin identity and current ModLoader configuration interface.
 * @return True when schema setup and required configuration access succeed.
 */
bool ReplayConfig::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->config == nullptr)
    {
        LOG_ERROR("Replay: configuration interface is unavailable");
        return false;
    }

    if (!self->config->InitializeFromSchema(self, &SCHEMA))
    {
        LOG_ERROR("Replay: config schema initialization failed");
        return false;
    }

    self->config->ValidateConfig(self, &SCHEMA);
    g_enabled.store(self->config->ReadBool(self, "General", "Enabled", DefaultEnabled));
    g_gameThreadEnabled = g_enabled.load();
    g_callbackChanged = false;
    g_readAfter = {};
    LOG_INFO("Replay: Enabled = %s", IsEnabled() ? "true" : "false");
#ifdef _DEBUG
    char legacyChoiceValue[8]{};
    const bool legacyChoiceRead = self->config->ReadString(self, "Debug",
        "DisableCommonAliens", legacyChoiceValue, sizeof(legacyChoiceValue), "");
    if (legacyChoiceRead && std::strcmp(legacyChoiceValue, "on") == 0)
    {
        if (!self->config->WriteBool(self, "Debug", "DisableCommonAliens", true))
        {
            LOG_WARN("Replay: legacy DisableCommonAliens = on could not be migrated, the reset will use the Boolean value exposed by ModLoader");
        }
        else
        {
            LOG_INFO("Replay: migrated legacy DisableCommonAliens = on to Boolean true");
        }
    }
    LOG_INFO("Replay: Debug DisableCommonAliens will be read when the ordinary reset begins");
#endif
    return true;
}

bool ReplayConfig::IsEnabled()
{
    return g_enabled.load();
}

void ReplayConfig::StartListening(IPluginSelf* self)
{
    if (self != nullptr && self->hooks != nullptr && self->hooks->UI != nullptr
        && self->hooks->UI->RegisterOnConfigChanged != nullptr
        && self->hooks->UI->UnregisterOnConfigChanged != nullptr)
    {
        self->hooks->UI->RegisterOnConfigChanged(self, &OnConfigChanged);
        g_listening = true;
    }
}

bool ReplayConfig::Refresh(IPluginSelf* self)
{
    if (self == nullptr || self->config == nullptr)
    {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_configMutex);
    const auto now = std::chrono::steady_clock::now();
    if (now >= g_readAfter)
    {
        // ReadBool refreshes the loader's file cache on both client and server.
        g_enabled.store(self->config->ReadBool(self, "General", "Enabled", DefaultEnabled));
        g_readAfter = now + std::chrono::seconds(1);
    }
    const bool enabled = g_enabled.load();
    const bool changed = enabled != g_gameThreadEnabled || g_callbackChanged;
    g_callbackChanged = false;
    g_gameThreadEnabled = enabled;
    return changed;
}

void ReplayConfig::StopListening(IPluginSelf* self)
{
    if (g_listening && self != nullptr && self->hooks != nullptr && self->hooks->UI != nullptr)
    {
        self->hooks->UI->UnregisterOnConfigChanged(self, &OnConfigChanged);
    }
    g_listening = false;
}

#ifdef _DEBUG
/** Reads the current Debug Boolean, defaulting to off when config access is absent.
 * @param self Plugin identity whose live configuration is queried.
 * @return The current DisableCommonAliens value.
 */
bool ReplayConfig::ReadDisableCommonAliens(IPluginSelf* self)
{
    return self != nullptr && self->config != nullptr
        && self->config->ReadBool(self, "Debug", "DisableCommonAliens", false);
}

/** Reads the current Debug Boolean without caching it during PluginInit.
 * @param self Plugin identity whose live configuration is queried.
 * @return Whether finale wave combat is suppressed, defaulting to false.
 */
bool ReplayConfig::ReadDisableEventAliens(IPluginSelf* self)
{
    return self != nullptr && self->config != nullptr
        && self->config->ReadBool(self, "Debug", "DisableEventAliens", false);
}

/** Reads the current Debug Boolean without caching it during PluginInit.
 * @param self Plugin identity whose live configuration is queried.
 * @return Whether door regeneration is disabled, defaulting to false.
 */
bool ReplayConfig::ReadDisableDoorResets(IPluginSelf* self)
{
    return self != nullptr && self->config != nullptr
        && self->config->ReadBool(self, "Debug", "DisableDoorResets", false);
}

/** Reads the current Debug Boolean without caching it during PluginInit.
 * @param self Plugin identity whose live configuration is queried.
 * @return Whether facility regeneration uses the short cooldown.
 */
bool ReplayConfig::ReadEnableShortCooldown(IPluginSelf* self)
{
    return self != nullptr && self->config != nullptr
        && self->config->ReadBool(self, "Debug", ShortRegenerationCooldownKey, false);
}
#endif
