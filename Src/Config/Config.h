/** Declares Replay's configuration initialization and setting accessors. */
#pragma once
#include "plugin.h"

namespace ReplayConfig
{
    constexpr bool DefaultEnabled = true;
    /** Initializes the schema and loads startup-stable Replay options.
     * @param self Plugin identity and configuration interface supplied by ModLoader.
     * @return True when required configuration initialization succeeds.
     */
    bool Initialize(IPluginSelf* self);
    /** Returns the startup-stable General.Enabled setting.
     * @return Whether Replay is enabled.
     */
    bool IsEnabled();
#ifdef _DEBUG
    /** Reads whether this reset should preserve common vent completion records.
     * @param self Plugin identity whose current ModLoader configuration is read.
     * @return The current Debug value, defaulting to false when unavailable.
     */
    bool ReadDisableCommonAliens(IPluginSelf* self);
#endif
#if defined(MODLOADER_CLIENT_BUILD) && defined(_DEBUG)
    inline constexpr char ShortRegenerationCooldownKey[] = "EnableShortCooldown";

    /** Reads whether door regeneration is disabled at the facility reset boundary.
     * @param self Plugin identity whose current ModLoader configuration is read.
     * @return The current Debug value, defaulting to false when unavailable.
     */
    bool ReadDisableDoorResets(IPluginSelf* self);
#endif
}
