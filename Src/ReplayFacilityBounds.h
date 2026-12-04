/**
 * Defines the explicitly configured three-dimensional actor-discovery box
 * for the first Forgotten Engine, independent of native bindings.
 */
#pragma once

/**
 * Stores the conservative authored-space box used to filter lifecycle-supplied
 * actors for the known Forgotten Engine facility.
 */
class ReplayFacilityBounds final
{
public:
    static constexpr double MinimumX = -3000.0;
    static constexpr double MinimumY = 424000.0;
    static constexpr double MinimumZ = 2500.0;
    static constexpr double MaximumX = 27000.0;
    static constexpr double MaximumY = 456000.0;
    static constexpr double MaximumZ = 10500.0;
};
