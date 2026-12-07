/** Supplies FE1's ordered door targets and authored save-record actions. */
#pragma once

#include <array>

#include "Services/Regeneration/DoorRegeneration.h"

namespace Replay
{
/** Stores ordinary removals and controller-linked initial states in commit order. */
class FE1DoorCatalog final
{
public:
    /** CL-130045 Malfunction on both sides, with all three saved flags clear. */
    static constexpr DoorInitialState InfectedState{2, 2, false, false, false};

    /** Preserves the original 34-target order, including all seven controller doors. */
    static constexpr std::array<DoorResetTarget, 34> Targets{{
        {{0x06D59FE7u, 0x4474BDF0u, 0x58DBE988u, 0xC0440BD6u}, InfectedState},
        {{0x1ABCFCE9u, 0x4223E9AFu, 0x20692183u, 0x82019EAFu}, std::nullopt},
        {{0x27292419u, 0x41EC2BC6u, 0x9650EEBAu, 0x7F25ACF2u}, InfectedState},
        {{0x2B01D736u, 0x47130FBCu, 0xFDE08FBCu, 0x490F177Du}, std::nullopt},
        {{0x31A20DD3u, 0x47933E4Bu, 0x3FBCB88Bu, 0x828323F6u}, std::nullopt},
        {{0x379E2EC8u, 0x44BF4A52u, 0x9C6B58A1u, 0x55542DF5u}, std::nullopt},
        {{0x4D52F2F5u, 0x497ED9E3u, 0xF3F623AAu, 0xDC7E5A2Eu}, std::nullopt},
        {{0x51024D4Eu, 0x42164ACDu, 0xEFC3CDA1u, 0x338F5822u}, std::nullopt},
        {{0x53A59276u, 0x43619895u, 0x1A646899u, 0xF7910F14u}, std::nullopt},
        {{0x65AA6F3Eu, 0x4D804F6Au, 0x292B7E94u, 0x8B48826Eu}, std::nullopt},
        {{0x67ADD916u, 0x471E88C5u, 0x31D60994u, 0xE42C44C0u}, std::nullopt},
        {{0x7107B93Cu, 0x4E5CCD2Fu, 0xDD12B9A6u, 0x4B3CC61Eu}, std::nullopt},
        {{0x75EC72BBu, 0x463FB61Cu, 0x45BA10B8u, 0x38B069AFu}, std::nullopt},
        {{0x790917D9u, 0x40766665u, 0xBBA90BA5u, 0x11AC97FAu}, std::nullopt},
        {{0x7BAED904u, 0x4523A8E5u, 0x3011F4B5u, 0x162A6C87u}, std::nullopt},
        {{0x8D5C7AAEu, 0x408DB6D1u, 0x0A0B6690u, 0x37844B58u}, std::nullopt},
        {{0x903B30BFu, 0x4CAC5A49u, 0xE2435081u, 0x6B1E16ABu}, std::nullopt},
        {{0x9127A8BCu, 0x4647DD68u, 0xB9B155ABu, 0x9F95F895u}, std::nullopt},
        {{0x948A6B5Fu, 0x4B917384u, 0x6C895585u, 0x11E3466Au}, std::nullopt},
        {{0xA5A1BD63u, 0x4CF093A7u, 0x265E4F81u, 0x8808DA7Bu}, InfectedState},
        {{0xAA616F2Du, 0x4BF163F1u, 0x106B06B1u, 0xF2CAE3C5u}, std::nullopt},
        {{0xAF5C80FBu, 0x4DAF5371u, 0x7AC588B1u, 0x8CDA9C88u}, InfectedState},
        {{0xAFD80C6Du, 0x4398B69Cu, 0xE0C36AB5u, 0x01950F0Bu}, std::nullopt},
        {{0xB3AE2351u, 0x41EB0ACEu, 0xCC48338Au, 0x4C85B0EBu}, std::nullopt},
        {{0xB5D965ACu, 0x411CE01Du, 0x01DF908Fu, 0x1CD39A77u}, std::nullopt},
        {{0xC6F6B7D0u, 0x4F8E3803u, 0x8728A9B4u, 0xFC53FF3Au}, InfectedState},
        {{0xCC2785D3u, 0x47E6337Cu, 0x957227A1u, 0xFF865389u}, std::nullopt},
        {{0xD1986967u, 0x4A70E8F9u, 0x643EB78Du, 0x22196138u}, InfectedState},
        {{0xD2193A0Du, 0x439B13FBu, 0x0F7D758Au, 0xA2D9D498u}, InfectedState},
        {{0xD688A1FBu, 0x4ED48AF4u, 0x90882185u, 0x2CA79A9Bu}, std::nullopt},
        {{0xD8B46445u, 0x4AD35FC3u, 0xF99B4EA3u, 0x4D6B2293u}, std::nullopt},
        {{0xE3981523u, 0x4CA1BD94u, 0x176167A4u, 0x7100C537u}, std::nullopt},
        {{0xF8B4570Cu, 0x43C6C008u, 0x96707289u, 0x3E5CD517u}, std::nullopt},
        {{0xFC233AD8u, 0x459672E1u, 0xE936E081u, 0x757C5CE3u}, std::nullopt},
    }};
};
}
