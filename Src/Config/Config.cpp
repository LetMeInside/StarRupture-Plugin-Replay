#include "Config.h"
#include "plugin_helpers.h"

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
        }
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
        return true;
    }

    bool IsEnabled()
    {
        return g_enabled;
    }

}
