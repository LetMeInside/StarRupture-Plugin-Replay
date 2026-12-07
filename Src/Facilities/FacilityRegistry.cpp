/** Composes Replay's fixed facility registration list. */
#include "FacilityRegistry.h"
#include "FE1/FE1Facility.h"

namespace Replay
{
std::span<const FacilityDefinition* const> FacilityRegistry::Definitions()
{
    static const FacilityDefinition* const definitions[]{&FE1Facility::Definition()};
    return definitions;
}
}
