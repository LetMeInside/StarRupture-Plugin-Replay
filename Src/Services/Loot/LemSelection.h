/** Selects distinct validated LEM replacements in the existing tier order. */
#pragma once

#ifdef MODLOADER_CLIENT_BUILD
#include "FoundableLootDefinition.h"

#include <algorithm>
#include <array>
#include <random>

namespace SDK
{
    class UAuItemDataBase;
    class UClass;
}

namespace Replay
{
/** Provides tier selection and native candidate validation for staged loot. */
class LemSelection final
{
public:
    /** Shuffles one tier and offers each candidate at most once to the supplied row handler. */
    template<typename TryCandidate, typename FinishRow>
    static void SelectTier(ReplayLemTier tier, std::span<const AuthoredLemRow> authoredRows,
        std::mt19937& random, TryCandidate tryCandidate, FinishRow finishRow)
    {
        std::array<std::size_t, LemCatalog::EligibleDefinitions.size()> candidates{};
        std::size_t candidateCount = 0;
        for (std::size_t index = 0; index < LemCatalog::EligibleDefinitions.size(); ++index)
        {
            if (LemCatalog::EligibleDefinitions[index].Tier == tier)
            {
                candidates[candidateCount++] = index;
            }
        }

        std::shuffle(candidates.begin(), candidates.begin() + candidateCount, random);
        std::size_t nextCandidate = 0;
        for (const auto& row : authoredRows)
        {
            if (row.Tier != tier)
            {
                continue;
            }

            bool selected = false;
            while (nextCandidate < candidateCount && !selected)
            {
                selected = tryCandidate(row, LemCatalog::EligibleDefinitions[candidates[nextCandidate++]]);
            }
            finishRow(row, selected);
        }
    }

    /** Returns a usable native Gem's CDO when class, category and MaxStack all qualify. */
    static SDK::UAuItemDataBase* GetGemDefault(SDK::UClass* itemClass, SDK::UClass* itemBase,
        SDK::UClass* gemBase, ReplayLemCategory category);
};
}
#endif
