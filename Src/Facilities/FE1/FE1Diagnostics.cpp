/**
 * Implements read-only observation of the placed Forgotten Engine progression actors.
 *
 * Observation is driven exclusively by native actor and world lifecycle callbacks.
 * The implementation never searches or iterates the global UObject array.
 */
#include "FE1Diagnostics.h"

#include "Native/NativeApi.h"
#include "Services/Facility/FacilityInspection.h"

#pragma push_macro("min")
#pragma push_macro("max")
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>

#include "plugin_helpers.h"

#include "Chimera_classes.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace
{
    constexpr char AccessPanelClassName[] = "BP_ForgottenEngine_EntryTerminal_C";

    struct AccessPanelClassMatch
    {
        SDK::FWeakObjectPtr Identity{};
        bool Matches = false;
    };

    std::unordered_map<const SDK::UStruct*, AccessPanelClassMatch> g_accessPanelClassMatches;
}

namespace Replay
{
FE1Diagnostics::FE1Diagnostics(IPluginSelf* self)
    : _self(self)
{
}

/** Filters one callback object by direct class identity and reports only target actors. */
void FE1Diagnostics::ObserveActor(SDK::AActor* actor)
{
    const auto cached = g_accessPanelClassMatches.find(actor->Class);
    if (cached != g_accessPanelClassMatches.end())
    {
        if (cached->second.Identity.ObjectIndex == actor->Class->Index
            && NativeApi::Functions().FoundableWeakValid(&cached->second.Identity))
        {
            if (cached->second.Matches)
            {
                ObserveAccessPanel(actor, AccessPanelClassName);
            }
            return;
        }

        g_accessPanelClassMatches.erase(cached);
    }

    bool isAccessPanel = actor->Class->GetName() == AccessPanelClassName;
    SDK::FWeakObjectPtr identity{};
    if (FacilityInspection::TryCaptureWeakIdentity(actor->Class, &identity))
    {
        g_accessPanelClassMatches.emplace(actor->Class,
            AccessPanelClassMatch{identity, isAccessPanel});
    }
    if (isAccessPanel)
    {
        ObserveAccessPanel(actor, AccessPanelClassName);
    }
}

void FE1Diagnostics::ClearClassClassificationCache()
{
    g_accessPanelClassMatches.clear();
}

/** Reports the exact exterior panel identity and its unchanged native transaction fields. */
void FE1Diagnostics::ObserveAccessPanel(SDK::AActor* panel, const std::string& className)
{
    Logf("exterior panel BeginPlay class = %s, actor = %s", className.c_str(), panel->GetFullName().c_str());
    ReportCurrentWorldMatch(panel, "exterior panel");
    WritePropertyLine(panel, "ItemNeededToUnlock", "panel ItemNeededToUnlock");
    WritePropertyLine(panel, "bWasActivated", "panel bWasActivated");
    WritePropertyLine(panel, "State", "panel State");
    WritePropertyLine(panel, "Recipe", "panel Recipe");
    WriteLine("panel interaction and Power Cell transaction are observed only; Replay does not modify them");
}

/** Resolves an actor's world through the mapped native level relationship. */
SDK::UWorld* FE1Diagnostics::ResolveActorWorld(SDK::AActor* actor) const
{
    if (actor == nullptr)
    {
        return nullptr;
    }

    SDK::ULevel* level = actor->GetLevel();
    if (level == nullptr)
    {
        return nullptr;
    }

    return *NativeApi::Functions().Mapped.LevelOwningWorld.In(level);
}

/** Compares the supplied actor's world with GWorld without invoking net-mode discovery. */
void FE1Diagnostics::ReportCurrentWorldMatch(SDK::AActor* actor, const char* label) const
{
    if (_self == nullptr || _self->hooks == nullptr || _self->hooks->Engine == nullptr)
    {
        Logf("%s world comparison unavailable: ModLoader engine interface missing", label);
        return;
    }

    SDK::UWorld* actorWorld = ResolveActorWorld(actor);
    SDK::UWorld* currentWorld = FacilityInspection::CurrentWorld(_self);
    if (actorWorld == nullptr || currentWorld == nullptr)
    {
        Logf("%s current world match unavailable: actor world or GWorld is null", label);
        return;
    }

    const bool isCurrentWorld = actorWorld == currentWorld;
    Logf("%s currentWorldMatch = %s, net mode omitted", label, isCurrentWorld ? "yes" : "no");
}

/** Prints a reflected scalar or object property, omitting unsupported container formats. */
void FE1Diagnostics::WritePropertyLine(void* object, const char* propertyName, const char* label) const
{
    PluginPropertyHandle property = FindProperty(object, propertyName);
    if (property == nullptr)
    {
        return;
    }

    const PluginPropertyKind kind = _self->hooks->ObjectProperties->GetPropertyKind(property);
    bool boolValue = false;
    int64_t integerValue = 0;
    double floatingPoint = 0.0;
    if (kind == PluginPropertyKind::Bool && _self->hooks->ObjectProperties->GetBoolProperty(object, property, &boolValue))
    {
        Logf("%s = %s", label, boolValue ? "true" : "false");
        return;
    }

    if (kind == PluginPropertyKind::Int && _self->hooks->ObjectProperties->GetIntProperty(object, property, &integerValue))
    {
        Logf("%s = %lld", label, static_cast<long long>(integerValue));
        return;
    }

    if (kind == PluginPropertyKind::Float && _self->hooks->ObjectProperties->GetFloatProperty(object, property, &floatingPoint))
    {
        Logf("%s = %.3f", label, floatingPoint);
        return;
    }

    if (kind == PluginPropertyKind::Enum && ReadEnumProperty(object, property, &integerValue))
    {
        Logf("%s = %lld", label, static_cast<long long>(integerValue));
        return;
    }

    if (kind == PluginPropertyKind::Object)
    {
        void* referencedObject = nullptr;
        if (_self->hooks->ObjectProperties->GetObjectProperty(object, property, &referencedObject))
        {
            const std::string referenceName = referencedObject != nullptr
                ? static_cast<SDK::UObject*>(referencedObject)->GetFullName()
                : "<null>";
            Logf("%s = %s", label, referenceName.c_str());
            return;
        }
    }

    Logf("%s unsupported reflected type", label);
}

/** Resolves one property by walking only the supplied object's reflected class hierarchy. */
PluginPropertyHandle FE1Diagnostics::FindProperty(void* object, const char* propertyName) const
{
    if (_self == nullptr || _self->hooks == nullptr || _self->hooks->ObjectProperties == nullptr || object == nullptr)
    {
        return nullptr;
    }

    return _self->hooks->ObjectProperties->FindPropertyOnObject(object, propertyName);
}

/** Reads a direct reflected object reference from the supplied live object. */
bool FE1Diagnostics::ReadObject(void* object, const char* propertyName, void** value) const
{
    PluginPropertyHandle property = FindProperty(object, propertyName);
    return property != nullptr && _self->hooks->ObjectProperties->GetObjectProperty(object, property, value);
}

/** Formats a direct reflected object reference without retaining it. */
std::string FE1Diagnostics::ReadObjectName(void* object, const char* propertyName) const
{
    void* referencedObject = nullptr;
    if (!ReadObject(object, propertyName, &referencedObject) || referencedObject == nullptr)
    {
        return {};
    }

    return static_cast<SDK::UObject*>(referencedObject)->GetName();
}

/** Reads a reflected enum storage value using its declared property width. */
bool FE1Diagnostics::ReadEnumProperty(void* object, PluginPropertyHandle property, int64_t* value) const
{
    if (object == nullptr || property == nullptr || value == nullptr)
    {
        return false;
    }

    const size_t size = _self->hooks->ObjectProperties->GetPropertySize(property);
    void* raw = _self->hooks->ObjectProperties->GetPropertyRawPtr(object, property);
    if (raw == nullptr)
    {
        return false;
    }

    if (size == sizeof(uint8_t))
    {
        *value = *static_cast<uint8_t*>(raw);
        return true;
    }

    if (size == sizeof(uint16_t))
    {
        *value = *static_cast<uint16_t*>(raw);
        return true;
    }

    if (size == sizeof(uint32_t))
    {
        *value = *static_cast<uint32_t*>(raw);
        return true;
    }

    if (size == sizeof(uint64_t))
    {
        *value = static_cast<int64_t>(*static_cast<uint64_t*>(raw));
        return true;
    }

    return false;
}

/** Writes a single unprefixed message through the ModLoader logging macro. */
void FE1Diagnostics::WriteLine(const char* line)
{
    LOG_INFO("Replay: %s", line);
}

/** Formats one targeted diagnostic line without retaining a logging sink. */
void FE1Diagnostics::Logf(const char* format, ...)
{
    char line[1024] = {};
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    WriteLine(line);
}
}
