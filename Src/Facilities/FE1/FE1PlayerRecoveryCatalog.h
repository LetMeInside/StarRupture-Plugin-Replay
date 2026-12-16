/** Defines static FE1 recovery geometry and its native Control Room door. */
#pragma once

#include "Facilities/FacilityDefinition.h"

namespace Replay
{
/** Supplies Control Room and Level 1 recovery geometry. */
class FE1PlayerRecoveryCatalog final
{
public:
/** Returns the retained Control Room recovery rule. */
    static const PlayerRecoveryDefinition& Definition()
    {
        static constexpr PlayerRecoveryRegion regions[]{
            {69.0, 389.0, 139.0, 532.0},
            {49.0, 527.0, 152.0, 665.0},
            {68.0, 660.0, 139.0, 776.0},
            {149.0, 580.0, 335.0, 632.0}};
        static const PlayerRecoveryDefinition definition{
            regions,
            -4933.841378579185,
            432066.45658972464,
            23.582173493385458,
            -6.31882434332326,
            6.31882434332326,
            23.582173493385458,
            6185.0,
            6640.0,
            8008.416343,
            443785.772928,
            6394.009083,
            {0xE3981523u, 0x4CA1BD94u, 0x176167A4u, 0x7100C537u},
            "03JM1CC1FKTV1XF8LLAK33GZ6",
            "03JM1CC1FKTV1XF8LLAK33GZ6"};
        return definition;
    }

    /** Returns both existing Control Room and mapped Level 1 recovery rules. */
    static std::span<const PlayerRecoveryDefinition> Definitions()
    {
        // One facility-aligned box covers the Level 1 restricted zone.
        static constexpr PlayerRecoveryRegion level1Regions[]{
            {313.0, 403.0, 910.0, 475.0}};
        static const PlayerRecoveryDefinition definitions[]{
            Definition(),
            {level1Regions, -4933.841378579185, 432066.45658972464,
                23.582173493385458, -6.31882434332326,
                6.31882434332326, 23.582173493385458,
                7468.0, 7740.0, 19548.745848, 436796.396364,
                7593.009154,
                {0xE3981523u, 0x4CA1BD94u, 0x176167A4u, 0x7100C537u},
                "03JM1CC1FKTV1XF8LLAK33GZ6",
                "AYOFNATHQWXWUMWFVMYXDQWOB"}};
        return definitions;
    }
};
}
