/** Declares the fixed set of facilities compiled into Replay. */
#pragma once

#include <span>

namespace Replay
{
struct FacilityDefinition;

/** Exposes the explicitly composed facilities without dynamic registration. */
class FacilityRegistry final
{
public:
    /** Returns the immutable registration list for this build. */
    static std::span<const FacilityDefinition* const> Definitions();
};
}
