/** Defines Replay's configuration schema and reads persistent plugin settings. */
#include "Config.h"
#include "plugin_helpers.h"

#ifdef _DEBUG
#include <cstring>
#endif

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
            "Suppress non-finale aliens inside Forgotten Engine facilities when they load"
        },
        {
            "Debug",
            "DisableDoorResets",
            ConfigValueType::Boolean,
            "false",
            "Skip facility-local door regeneration and replay-only RedKeycard restrictions"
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

    bool g_enabled = ReplayConfig::DefaultEnabled;
}

namespace ReplayConfig
{
    /** Initializes and validates Replay settings, including legacy Debug config migration.
     * @param self Plugin identity and current ModLoader configuration interface.
     * @return True when schema setup and required configuration access succeed.
     */
    bool Initialize(IPluginSelf* self)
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
        g_enabled = self->config->ReadBool(self, "General", "Enabled", DefaultEnabled);
        LOG_INFO("Replay: Enabled = %s", g_enabled ? "true" : "false");
#ifdef _DEBUG
        char legacyChoiceValue[8]{};
        const bool legacyChoiceRead = self->config->ReadString(self, "Debug",
            "DisableCommonAliens", legacyChoiceValue, sizeof(legacyChoiceValue), "");
        if (legacyChoiceRead && std::strcmp(legacyChoiceValue, "on") == 0)
        {
            if (!self->config->WriteBool(self, "Debug", "DisableCommonAliens", true))
            {
                LOG_WARN("Replay: legacy DisableCommonAliens=on could not be migrated; the reset will use the Boolean value exposed by ModLoader");
            }
            else
            {
                LOG_INFO("Replay: migrated legacy DisableCommonAliens=on to Boolean true");
            }
        }
        LOG_INFO("Replay: Debug DisableCommonAliens will be read when the ordinary reset begins");
#endif
        return true;
    }

    bool IsEnabled()
    {
        return g_enabled;
    }

#ifdef _DEBUG
    /** Reads the current Debug Boolean, defaulting to off when config access is absent.
     * @param self Plugin identity whose live configuration is queried.
     * @return The current DisableCommonAliens value.
     */
    bool ReadDisableCommonAliens(IPluginSelf* self)
    {
        return self != nullptr && self->config != nullptr
            && self->config->ReadBool(self, "Debug", "DisableCommonAliens", false);
    }

    /** Reads the current Debug Boolean without caching it during PluginInit.
     * @param self Plugin identity whose live configuration is queried.
     * @return Whether door regeneration is disabled, defaulting to false.
     */
    bool ReadDisableDoorResets(IPluginSelf* self)
    {
        return self != nullptr && self->config != nullptr
            && self->config->ReadBool(self, "Debug", "DisableDoorResets", false);
    }

    /** Reads the current Debug Boolean without caching it during PluginInit.
     * @param self Plugin identity whose live configuration is queried.
     * @return Whether facility regeneration uses the short cooldown.
     */
    bool ReadEnableShortCooldown(IPluginSelf* self)
    {
        return self != nullptr && self->config != nullptr
            && self->config->ReadBool(self, "Debug", ShortRegenerationCooldownKey, false);
    }
#endif

}
