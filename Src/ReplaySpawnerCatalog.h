/**
 * Supplies Replay's minimal runtime set of verified ordinary Forgotten Engine spawner identities.
 * It omits finale placements and unresolved records, and has Debug-only common/event classification.
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string_view>

/**
 * Holds only the 109 verified non-finale native SpawnerGuid values for the controlled proof.
 * The research catalog remains the source for placement provenance and authored metadata.
 */
class ReplaySpawnerCatalog final
{
public:
    /** Returns true when the four native FGuid words belong to the proof catalog. */
    static bool ContainsGuid(std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d)
    {
        char formattedGuid[37]{};
        std::snprintf(formattedGuid, sizeof(formattedGuid), "%08X-%08X-%08X-%08X",
            static_cast<unsigned int>(a), static_cast<unsigned int>(b),
            static_cast<unsigned int>(c), static_cast<unsigned int>(d));
        for (const std::string_view guid : OrdinaryNonFinaleGuids)
        {
            if (guid == formattedGuid)
            {
                return true;
            }
        }
        return false;
    }

#ifdef _DEBUG
    /** Identifies only the catalog's non-finale A/B vent placements as common aliens. */
    static bool IsCommonAlienGuid(std::uint32_t a, std::uint32_t b, std::uint32_t c,
        std::uint32_t d)
    {
        return ContainsGuid(a, b, c, d) && !IsEventDrivenEncounterGuid(a, b, c, d);
    }

    /** Includes the verified B vent outside the 109-entry ordinary reset proof. */
    static bool IsNonEventSpawnerGuid(std::uint32_t a, std::uint32_t b, std::uint32_t c,
        std::uint32_t d)
    {
        return IsCommonAlienGuid(a, b, c, d)
            || (a == 0x0946DCBFu && b == 0x419A5747u && c == 0x504321A5u && d == 0xF862CC2Bu);
    }
#endif

    /** The fixed number of verified ordinary identities represented below. */
    static constexpr std::size_t OrdinaryNonFinaleCount = 109;

    /** Returns true for either cooked World Partition cell containing catalog actors. */
    static bool IsRelevantCookedCell(std::string_view cellName)
    {
        return cellName == "03JM1CC1FKTV1XF8LLAK33GZ6"
            || cellName == "AYOFNATHQWXWUMWFVMYXDQWOB";
    }

private:
#ifdef _DEBUG
    /** Lists the authored Encounter_A/B entries that remain event-driven during filtering. */
    static bool IsEventDrivenEncounterGuid(std::uint32_t a, std::uint32_t b,
        std::uint32_t c, std::uint32_t d)
    {
        char formattedGuid[37]{};
        std::snprintf(formattedGuid, sizeof(formattedGuid), "%08X-%08X-%08X-%08X",
            static_cast<unsigned int>(a), static_cast<unsigned int>(b),
            static_cast<unsigned int>(c), static_cast<unsigned int>(d));
        for (const std::string_view guid : EventDrivenEncounterGuids)
        {
            if (guid == formattedGuid)
            {
                return true;
            }
        }
        return false;
    }

    inline static constexpr std::array<std::string_view, 11> EventDrivenEncounterGuids{
        "65072A5E-28385674-E13A6F7F-510EF9EF",
        "6FCF03CE-64BBB0B0-26AEAB33-971EC0AC",
        "CFA817E2-6016222A-2AEB6A80-3DD94FEA",
        "7F559B4D-BE471F6E-620E9134-4A1BA0B0",
        "9081EE84-A14AEFAA-AD9C2A42-610D25DB",
        "684176B1-830F9457-8337F943-CF05EE11",
        "A3B9A118-1487BABD-40871F63-AC461065",
        "27DEA116-AD6ACB11-90B1A3EF-01AA2982",
        "57306AE2-912862FC-5FCEB57F-600A1A82",
        "AFAE0A2A-B0AF1254-5F507B90-078E0BF5",
        "F6B2C875-D3172F5D-DC379205-85CC5623",
    };
#endif

    /** Native GUID spellings copied from verified catalog entries, not save records. */
    inline static constexpr std::array<std::string_view, OrdinaryNonFinaleCount> OrdinaryNonFinaleGuids{
        "AA658712-E2E17ACA-DE4E2111-26C10D0F",
        "65BE78F2-A97B1FB8-5B2EC08C-808A9962",
        "69BFFFD2-4758B73B-0BDD64D7-A6D1E187",
        "95F5B152-9B1CC520-3782BBF0-96968E90",
        "70B900F0-868EC123-30009DDF-A5DE66E5",
        "8C95F298-DB62C0CE-54FF068C-66C3366D",
        "9AD35045-83D4F1B1-5B0B42F7-BC38124B",
        "2D1FC00E-8161B6BC-B0FE508A-A85DF05D",
        "F2C6D03D-9796BB43-CE8D730F-7318E4CC",
        "84CA93BA-9CA4F7AB-D0356B54-94CE15B1",
        "71534857-CFE823DF-00000983-A03520AE",
        "FE204EED-ECC781FA-90F24048-293721D3",
        "68E7F2EB-DE3112EE-62C7F741-CA468BCE",
        "37FD38E1-2EC0FA9F-83BF65CC-EE282AE3",
        "BE44B95E-8D12A862-131608B2-8A9081F4",
        "2BC838C6-D00AFA6F-9F4498C3-0B9498CE",
        "26158CA5-1F06880D-2880283E-8DED4F2E",
        "443567D7-FA9D281E-8DFD6A9C-2CB80742",
        "048E1BA0-1C57D253-9FE7ABF5-62FF63BE",
        "BB4CBA6E-23DA7EA1-C1F0789C-88CAE707",
        "1D3A96A4-08BBE53E-97E200DB-FBFCB510",
        "5EBD632E-30944172-E393C4C8-BA2AE65A",
        "9CFFB616-4D2D7F17-058E14BE-27C07E93",
        "6D356A8A-CF5EE288-BE60B9B5-B24FCB83",
        "EF354D3F-7E3A318E-0B3A5767-4B15C463",
        "6AB5D564-762606D7-9277A8F7-0CAFFCAC",
        "DF28AE40-AEE603DD-A137A79E-CF4D3076",
        "E662FCC9-113E8922-F8BE8694-3CE13E8C",
        "EDD9A45D-C2C20D39-05822740-EF59EC26",
        "935E1207-CACD8C30-D241CF69-1D0805FA",
        "EC95723C-7C22026D-F2DB4652-0BB54027",
        "85D3FC78-357FCE82-24BC333B-26F1C564",
        "4D928E0E-82472340-FC5FE6F7-B1FB9BB5",
        "FD46FD06-F7205954-2D6549B2-6596AB89",
        "B2A47D95-BF287D0D-C50398D3-3F0928CE",
        "355B0833-9F264C89-5F6B07EF-8DB45A2A",
        "F5F97BA6-688FDEE8-59FB18D9-A9B91BEB",
        "73316315-71D0FAF7-33672F9C-2E4AC115",
        "EFA9D081-E467D363-4AED7524-15EC7F1F",
        "F4494E1D-8BE5AB51-CC73811C-67E5C249",
        "F3E151D8-B2087B73-33B1ECDE-6A6E36F6",
        "6262E20C-1A938AD8-06E84BF3-8219555E",
        "C3520A22-54857C35-0E215015-3A59B7D9",
        "D293FDF6-2419111C-5E08C085-427994DD",
        "C3A5CEF3-8798B606-57AC3DAA-4D2F89BE",
        "61DC9FB2-0F22A4BB-8C80F2CD-F712D8D0",
        "B21BC401-5498B482-455F73ED-B1C32437",
        "5DDBDC48-B046A022-DB5A3DCB-5726C2DF",
        "A0BF5640-CB62ECDF-35675774-D73A1EDF",
        "4B039828-4D769216-74F71703-430E8320",
        "0E1E78BD-78034B23-6689E4BB-723F3B9F",
        "B90C9BC4-1694664F-E0DCA16D-7E28D4BD",
        "F378FE6D-B129C3BC-F37CBB0B-63D59A9B",
        "E0B8BA19-F870CA7E-931296E5-E04B03D8",
        "B9432E40-60B79FC3-EC0CF156-A551D63A",
        "D150E910-0A885F9E-EFC3DDAC-13507AF1",
        "8128041D-36C2610A-28D8196B-B00156C5",
        "25361C8B-9C5A1732-B0BC871F-F531AFF5",
        "8533585F-320C12DC-7E3A5B33-A58C95B4",
        "9E11C49E-76C13E4C-9986A54F-4CCED88B",
        "76061DC7-E6C3B926-B78F35A1-6B463EC2",
        "03AB3C78-FC717E8A-295FB720-567DFBC2",
        "913AD420-F21AFDE3-39F741DB-B1994F35",
        "0EA16954-AAF35898-42FE6B6E-F4C2BB23",
        "7F33671D-212A9787-4EB34D4F-CCE3A29E",
        "3A438A73-36DBAA38-885E03EE-D47E38C3",
        "4A7D892A-9E0C46E4-A0A978A4-FFA93A76",
        "F0090683-F8C30818-D433CD92-093A9812",
        "9B9B4284-9D061A59-9455899E-C13F9C67",
        "CF1EC23C-5F3DEE72-134E176D-3BF37E2B",
        "DA0FE7C0-39EA58EE-4EF0D32A-33E25063",
        "66617FF5-5B435BFE-A46FD763-44866F58",
        "7A7DE785-EC24F976-ADFC2BA3-7001871A",
        "E8188A8C-EEA3B403-F3E9A177-D3392C3C",
        "E00AF4DB-2ABC6BB0-79C89D10-ACBE880F",
        "33C5DBBE-E1804209-8CAB87DA-FECB7DFF",
        "906F2FA7-2A91F3DB-E8A093C6-E8F2B478",
        "D52AB0B7-293F6515-64889D30-9AFAF7DF",
        "403F3A3A-6B8EFB56-DD3C0BE7-1C72FB41",
        "D801ABF4-CDAED64C-555DF709-EC2DAC5E",
        "96161FAB-C94DF9A0-5ADDA37B-7A6A0766",
        "A90A5DAD-4A5598E7-9116702E-52479659",
        "254E50E8-97B639E1-FC54905F-4967929B",
        "8104811B-E6405035-585317A7-5008AF65",
        "7F1C85FE-A54C39A9-F9A2994D-05A2D565",
        "5E110E48-6384A5DD-68C5E8A6-59F3CEE6",
        "945C9884-A02D78AD-2B766134-3C9DB0A2",
        "D44E9892-4BF6E078-CBFC726A-213B4E07",
        "D500F728-EFAFAC0C-F26B98A4-2BAA92E3",
        "FAE2D6A8-E4AED546-E3639752-2FCB9BC1",
        "E58F6E1F-F7E80633-FE00589E-4AE03E24",
        "0DE1CEA7-34900130-CDD05E8E-98E3646A",
        "7B538E48-64277976-F9981A50-F69DE0BA",
        "E5844D70-05939E26-05BDF07D-F8B0AFBB",
        "8FC05CE5-A3C7A6A2-4101E58F-BB448649",
        "726B168B-462D84CC-1EB53D4D-2769EBD5",
        "3F7A6704-796A1A2B-9D67C7C9-28D3771F",
        "BC321935-42D85751-90952A0E-ABE3C9C3",
        "65072A5E-28385674-E13A6F7F-510EF9EF",
        "6FCF03CE-64BBB0B0-26AEAB33-971EC0AC",
        "CFA817E2-6016222A-2AEB6A80-3DD94FEA",
        "7F559B4D-BE471F6E-620E9134-4A1BA0B0",
        "9081EE84-A14AEFAA-AD9C2A42-610D25DB",
        "684176B1-830F9457-8337F943-CF05EE11",
        "A3B9A118-1487BABD-40871F63-AC461065",
        "27DEA116-AD6ACB11-90B1A3EF-01AA2982",
        "57306AE2-912862FC-5FCEB57F-600A1A82",
        "AFAE0A2A-B0AF1254-5F507B90-078E0BF5",
        "F6B2C875-D3172F5D-DC379205-85CC5623",
    };
};

