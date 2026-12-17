/** Declares Replay's configuration initialization and setting accessors. */
#pragma once
#include "plugin.h"

class ReplayConfig final
{
public:
    static constexpr bool DefaultEnabled = true;
    /** Initializes the schema and loads Replay options.
     * @param self Plugin identity and configuration interface supplied by ModLoader.
     * @return True when required configuration initialization succeeds.
     */
    static bool Initialize(IPluginSelf* self);
    /** Returns the current General.Enabled setting.
     * @return Whether Replay is enabled.
     */
    static bool IsEnabled();
    /** Registers the available loader change callback after runtime initialization. */
    static void StartListening(IPluginSelf* self);
    /** Refreshes the setting through the loader on the game thread.
     * @return True when the game thread observes a change.
     */
    static bool Refresh(IPluginSelf* self);
    /** Unregisters the loader callback before the plugin interface is released. */
    static void StopListening(IPluginSelf* self);
#ifdef _DEBUG
    /** Reads whether this reset should preserve common vent completion records.
     * @param self Plugin identity whose current ModLoader configuration is read.
     * @return The current Debug value, defaulting to false when unavailable.
     */
    static bool ReadDisableCommonAliens(IPluginSelf* self);

    /** Reads whether native FE1 wave events should play without entering combat state.
     * @param self Plugin identity whose current ModLoader configuration is read.
     * @return The current Debug value, defaulting to false when unavailable.
     */
    static bool ReadDisableEventAliens(IPluginSelf* self);

    inline static constexpr char ShortRegenerationCooldownKey[] = "EnableShortCooldown";

    /** Reads whether door regeneration is disabled at the facility reset boundary.
     * @param self Plugin identity whose current ModLoader configuration is read.
     * @return The current Debug value, defaulting to false when unavailable.
     */
    static bool ReadDisableDoorResets(IPluginSelf* self);

    /** Reads whether facility regeneration uses the short Debug cooldown.
     * @param self Plugin identity whose current ModLoader configuration is read.
     * @return Whether the cooldown is shortened, defaulting to false.
     */
    static bool ReadEnableShortCooldown(IPluginSelf* self);
#endif

private:
    /** Applies a loader UI edit before the loader finishes writing its INI. */
    static void OnConfigChanged(const char* section, const char* key, const char* value);
};
