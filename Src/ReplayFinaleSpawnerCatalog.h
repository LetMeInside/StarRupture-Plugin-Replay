/**
 * Holds the verified finale-owned Forgotten Engine spawner identities used
 * only for clean-state admission. The timeline system remains their owner.
 */
#pragma once

#include <array>
#include <cstdint>
#include <cstring>

/**
 * Represents the 42 verified finale spawners and their existing World
 * Partition cells without exposing them to the ordinary reset operation.
 */
class ReplayFinaleSpawnerCatalog final
{
public:
    /** Returns the fixed native GUIDs used for read-only Mass admission checks. */
    static const std::array<std::array<std::uint32_t, 4>, 42>& GuidWords()
    {
        return FinaleGuidWords;
    }

    /** Identifies only existing authored source and generated finale cells. */
    static bool IsRelevantCell(const char* cellName)
    {
        if (cellName == nullptr)
        {
            return false;
        }

        return std::strcmp(cellName, "03JM1CC1FKTV1XF8LLAK33GZ6") == 0
            || std::strcmp(cellName, "AYOFNATHQWXWUMWFVMYXDQWOB") == 0
            || std::strcmp(cellName, "3805HNIVPJ4QZD0DISUJO4TOI") == 0
            || std::strcmp(cellName, "LI_FE_1_LD2") == 0;
    }

private:
    /** Verified GUIDs sourced from the research catalog's finale sequence bindings. */
    inline static constexpr std::array<std::array<std::uint32_t, 4>, 42> FinaleGuidWords{
            {{ 0x02F8FA36u, 0x10E70B89u, 0x46DB914Eu, 0xF3CCE1EFu },
                { 0xDA6F8482u, 0x9946B647u, 0xEE1B2222u, 0x0776C509u },
                { 0xE54ED640u, 0x5DF81DF8u, 0x47343100u, 0x4F3A4FAFu },
                { 0x46D52AE4u, 0x8EED6DA5u, 0x93676C84u, 0xFC9E3D26u },
                { 0xEC93FCA3u, 0xB9009A0Du, 0x0D59854Du, 0x504FC238u },
                { 0xBD681A23u, 0x08DCF9FEu, 0xF4DA987Du, 0x079EF920u },
                { 0xAE0DFEFDu, 0x9F6B6B3Cu, 0x12AD1851u, 0x154E2A56u },
                { 0xD6A0D330u, 0x4F9C2BB9u, 0xA2C566C9u, 0x10567293u },
                { 0x7B1E0AAAu, 0xFB175955u, 0x1CC2AE5Fu, 0x3A60745Au },
                { 0x61DC4EBCu, 0xB13D8905u, 0x40CE5BDCu, 0xDAE6494Au },
                { 0x4B0A7489u, 0x9C6CEA35u, 0x618C6C35u, 0x46736BCBu },
                { 0x4F0F4129u, 0xC3ABCB0Du, 0x2691DDB6u, 0xF8901610u },
                { 0x13971962u, 0xEF2CBABCu, 0xE0F0D081u, 0x9A6104E9u },
                { 0x8CEDCEE0u, 0xB0F8D95Au, 0xE7F6980Fu, 0xC141ECD5u },
                { 0xBF46BD32u, 0xFE9DB928u, 0x053DCBC9u, 0x8C547106u },
                { 0x4BAFB266u, 0x99C3FC67u, 0x27A72380u, 0xCF791522u },
                { 0x79DD5F63u, 0xB7108444u, 0x98131D74u, 0x70A1880Fu },
                { 0x7B951E29u, 0x9EB1CC80u, 0xC223143Bu, 0xF5EEC6C4u },
                { 0x31538A72u, 0xB785B3AFu, 0x2A187F41u, 0x5687FA6Eu },
                { 0x5D1185A1u, 0x29F935C8u, 0x68965EEAu, 0xFA3E4533u },
                { 0xEE85565Eu, 0x7945E818u, 0x7675580Cu, 0xF7D0EE2Au },
                { 0x1E33E02Eu, 0x17FC500Bu, 0x84893ECFu, 0x3BD3BBE3u },
                { 0x5F88B81Cu, 0x3B48350Au, 0x8BD8BAA6u, 0x04AC4330u },
                { 0x19CA53B8u, 0xE7AFE5E6u, 0xB79ECD5Du, 0x6218E9FFu },
                { 0x06125693u, 0x0A4CA9A9u, 0x28930E2Cu, 0xF6B3C610u },
                { 0xB5228BE8u, 0x14EE630Cu, 0xB93CE0CDu, 0x8B7025DEu },
                { 0xBC96F4D5u, 0x73361A11u, 0x90330678u, 0xAB93C8F1u },
                { 0x862A3392u, 0xADFC743Bu, 0xA274B11Cu, 0xE8A70658u },
                { 0x44CF89E1u, 0x4D9E7C30u, 0xDCA8CE7Eu, 0x08689930u },
                { 0x84325A84u, 0x13D74D06u, 0x1B0CFCE9u, 0x704145A0u },
                { 0xC86D5BD2u, 0xAAA418FEu, 0xCDB2FA7Du, 0xC3E35EC7u },
                { 0xFF9D4242u, 0xCAF77B8Fu, 0x3F57578Au, 0xE56F816Cu },
                { 0x98E6E579u, 0x30E9D112u, 0x87B90E4Fu, 0x954D0C21u },
                { 0x6CB1A7F8u, 0xFC368310u, 0x31AF6742u, 0x81995AF0u },
                { 0x64D7490Au, 0x68C55D84u, 0xD583FB67u, 0x3C88BB9Au },
                { 0xE25813F4u, 0x00747798u, 0x53774CE0u, 0x8A707284u },
                { 0xC2720D31u, 0xC9C16AA1u, 0x0B40650Du, 0x3C74FFBCu },
                { 0xB5A7D3E9u, 0xA5F4929Fu, 0xA4A1A501u, 0x2AF9FE3Bu },
                { 0x96CBA2D1u, 0x768037EDu, 0x55C22B8Au, 0x6130C2C4u },
                { 0xDB01C1A4u, 0x7FC59FEEu, 0x840D9061u, 0xC19F0C11u },
                { 0xD251401Fu, 0x28DE8103u, 0x39906EC1u, 0x4A1C243Fu },
                { 0x83009D9Cu, 0xBD36933Au, 0xB475603Au, 0x736176D7u }}
        };
};
