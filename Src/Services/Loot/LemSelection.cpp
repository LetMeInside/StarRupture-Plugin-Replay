/** Validates replacement Gem definitions through the existing SDK object fields. */
#include "LemSelection.h"
#include "Native/NativeApi.h"

#include <type_traits>

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "AuItems_classes.hpp"
#include "Chimera_classes.hpp"
#include "CoreUObject_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#define REPLAY_MAPPED_VALUE(Field, Object, Type) \
    (*reinterpret_cast<std::conditional_t<std::is_const_v<std::remove_pointer_t<decltype(Object)>>, const Type, Type>*>(NativeApi::Functions().Mapped.Field.In(Object)))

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
    return REPLAY_MAPPED_VALUE(ItemUiType, item, decltype(SDK::UAuItemDataBase::UIItemType))
            == expectedType
        && REPLAY_MAPPED_VALUE(ItemMaxStack, item,
            decltype(SDK::UAuItemDataBase::MaxStack)) > 0 ? item : nullptr;
}
}
