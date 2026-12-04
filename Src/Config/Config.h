#pragma once
#include "plugin.h"

namespace ReplayConfig
{
    constexpr bool DefaultEnabled = true;
    bool Initialize(IPluginSelf* self);
    bool IsEnabled();
}
