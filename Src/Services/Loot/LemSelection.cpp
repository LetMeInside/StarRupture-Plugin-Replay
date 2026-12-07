/** Validates replacement Gem definitions through the existing SDK object fields. */
#include "LemSelection.h"

#ifdef MODLOADER_CLIENT_BUILD
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "AuItems_classes.hpp"
#include "Chimera_classes.hpp"
#include "CoreUObject_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
SDK::UAuItemDataBase* LemSelection::GetGemDefault(SDK::UClass* itemClass, SDK::UClass* itemBase,
    SDK::UClass* gemBase, ReplayLemCategory category)
{
    if (!itemClass || !itemBase || !gemBase || !itemClass->IsSubclassOf(itemBase)
        || !itemClass->IsSubclassOf(gemBase))
    {
        return nullptr;
    }
    auto* object = itemClass->ClassDefaultObject;
    if (!object || object->Class != itemClass)
    {
        return nullptr;
    }
    auto* item = static_cast<SDK::UAuItemDataBase*>(object);
    auto expectedType = SDK::EUIItemType::None;
    switch (category)
    {
    case ReplayLemCategory::Survival:
        expectedType = SDK::EUIItemType::GemSurvival;
        break;
    case ReplayLemCategory::Movement:
        expectedType = SDK::EUIItemType::GemMovement;
        break;
    case ReplayLemCategory::Combat:
        expectedType = SDK::EUIItemType::GemCombat;
        break;
    default:
        return nullptr;
    }
    return item->UIItemType == expectedType && item->MaxStack > 0 ? item : nullptr;
}
}
#endif
