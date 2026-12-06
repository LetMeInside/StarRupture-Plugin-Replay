/**
 * Lists authored FE1 cysts and exact door-progression infection volumes admitted by reset.
 * GUIDs are cooked placement identities, never runtime Mass entity IDs.
 */
#pragma once

#ifdef MODLOADER_CLIENT_BUILD
#include <array>
#include <cstddef>
#include <cstdint>

namespace Replay
{
/** Supplies immutable native GUID keys for validated FE1 infection actors. */
class ReplayInfectionCatalog final
{
public:
    /** Stores the four native FGuid words for one authored placement. */
    struct Placement
    {
        std::array<std::uint32_t, 4> Guid;
    };

    /** Stores one verified FE1 infection controller and its authored resident cell. */
    struct AreaVolumePlacement
    {
        std::array<std::uint32_t, 4> Guid;
        const char* Cell;
    };

    /** All 34 authored BP_InfectionCyst placements in FE1 cells 03JM and AYOF. */
    static constexpr std::array<Placement, 34> Placements{{
        {{{0xB42329EA, 0x4AC95F9F, 0x17186584, 0x15445D13}}},
        {{{0x8CB1948C, 0x43C2455F, 0x60252FBE, 0x755BD652}}},
        {{{0xB42CAABA, 0x4CD9F667, 0xE7EE79BA, 0xCECB112F}}},
        {{{0x117E7A18, 0x4F990F33, 0x2B1E4E93, 0x9B1AF391}}},
        {{{0xC9F751F1, 0x4E732092, 0x0441DEBC, 0x7841D5CE}}},
        {{{0x182D7AC0, 0x4BB5E7A8, 0x543F609E, 0x767E57EB}}},
        {{{0xE8C89BCE, 0x41AED0C4, 0x9F36E1BE, 0x1B37918D}}},
        {{{0x4C41296F, 0x4B6489C9, 0xB9BB3CA9, 0x5C76D287}}},
        {{{0x80F423FC, 0x4BD536C5, 0x5D17FCB0, 0x91091576}}},
        {{{0xBD612BB6, 0x471B6904, 0x337CFAB5, 0xA8A0FE07}}},
        {{{0x3D888531, 0x4B79291F, 0xF7B8788B, 0xB4DFC693}}},
        {{{0x592FB738, 0x481A38E0, 0x074B0EAE, 0x9CD7F72F}}},
        {{{0x470CE977, 0x41E8BFC0, 0x7D0054BA, 0x8326C23A}}},
        {{{0xAE3C94D5, 0x4C66447F, 0xCA133E95, 0xAFD549B5}}},
        {{{0x215276B7, 0x4C777B15, 0x7216C485, 0x11B1727C}}},
        {{{0x6648F2CD, 0x4C9EE210, 0x682F7C86, 0x4052457A}}},
        {{{0xA0ABE774, 0x4AC006EA, 0xFEDC3898, 0x3DAE36A5}}},
        {{{0x512BA464, 0x4A63168C, 0xC088C2A2, 0x4AB80238}}},
        {{{0x7008FCAA, 0x4672E9C6, 0x58ABE49F, 0x593EC512}}},
        {{{0xD42CA3D3, 0x433F77EB, 0x4DD9968F, 0x61E3DD42}}},
        {{{0x4D10197E, 0x4CFA7F71, 0x3C849B96, 0x7ECEDD32}}},
        {{{0xC20B01A6, 0x491341F8, 0x2BDCB3A3, 0xE66F76FF}}},
        {{{0x2818DF93, 0x470D13C9, 0x0525F285, 0xDD6A2BD1}}},
        {{{0xEB0FF882, 0x43E87636, 0x55875D91, 0xF9A4ED9B}}},
        {{{0xBDBF67CB, 0x4879BD28, 0x684BA99D, 0x5BC72B4E}}},
        {{{0x94E8534C, 0x4D90CC12, 0x0745C4BA, 0x0CB0803E}}},
        {{{0x24F0D99C, 0x4FD802F9, 0x346CC58F, 0x55848F9A}}},
        {{{0xFA10BED8, 0x4609D281, 0x4D9EDA9F, 0x383C0DCA}}},
        {{{0x6A0AB381, 0x4D551192, 0x39753D8F, 0x431E9B25}}},
        {{{0x7E71CB4A, 0x49C3901B, 0x917EE384, 0xB0A1A18F}}},
        {{{0xAD2A9753, 0x45A004F2, 0xA24569A6, 0xCA86D19F}}},
        {{{0xEF95C636, 0x492D20DB, 0xA08CD69A, 0x78583DCB}}},
        {{{0x12CB7DE3, 0x4494A2FF, 0xC5A8029D, 0xF99F4E3E}}},
        {{{0x61E4F4B8, 0x4A6D3A62, 0x5BB6FEB3, 0x1009E419}}}
    }};

    /** Eight explicit FE1 controllers whose complete authored effects are facility-local. */
    static constexpr std::array<AreaVolumePlacement, 8> DoorProgressionVolumes{{
        {{{0xE98DFCE5, 0x4A16FE1E, 0x912C4F8C, 0x627DA77B}}, "03JM1CC1FKTV1XF8LLAK33GZ6"},
        {{{0x6C3BF111, 0x4B4E41AB, 0x70C6C7A4, 0xF27412C4}}, "AYOFNATHQWXWUMWFVMYXDQWOB"},
        {{{0xF866243D, 0x4774495A, 0xCC566399, 0x65D85268}}, "AYOFNATHQWXWUMWFVMYXDQWOB"},
        {{{0xB41D2EEA, 0x403377A1, 0xF1A13894, 0x7B9A673E}}, "AYOFNATHQWXWUMWFVMYXDQWOB"},
        {{{0xBE88DD4A, 0x472F5143, 0x4B5A9F9E, 0x87F8822A}}, "AYOFNATHQWXWUMWFVMYXDQWOB"},
        {{{0x7F6D5677, 0x4657AE4C, 0x7862208A, 0x8033FB50}}, "AYOFNATHQWXWUMWFVMYXDQWOB"},
        {{{0xF1E9CBA7, 0x4376C52B, 0xC79106AD, 0x4DB5F85D}}, "AYOFNATHQWXWUMWFVMYXDQWOB"},
        {{{0x10E712D7, 0x4F171A4D, 0x83F786A8, 0xE74C2092}}, "AYOFNATHQWXWUMWFVMYXDQWOB"}
    }};

    /** Finds one authored placement by its four native GUID words. */
    static constexpr std::size_t FindIndex(std::uint32_t a, std::uint32_t b,
        std::uint32_t c, std::uint32_t d)
    {
        for (std::size_t index = 0; index < Placements.size(); ++index)
        {
            const auto& guid = Placements[index].Guid;
            if (guid[0] == a && guid[1] == b && guid[2] == c && guid[3] == d)
            {
                return index;
            }
        }

        return Placements.size();
    }

    /** Finds one selected door-progression controller by its native GUID words. */
    static constexpr std::size_t FindAreaVolumeIndex(std::uint32_t a, std::uint32_t b,
        std::uint32_t c, std::uint32_t d)
    {
        for (std::size_t index = 0; index < DoorProgressionVolumes.size(); ++index)
        {
            const auto& guid = DoorProgressionVolumes[index].Guid;
            if (guid[0] == a && guid[1] == b && guid[2] == c && guid[3] == d)
            {
                return index;
            }
        }

        return DoorProgressionVolumes.size();
    }
};
}
#endif
