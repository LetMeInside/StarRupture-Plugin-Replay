/**
 * Implements read-only observation of the placed Forgotten Engine progression actors.
 *
 * Observation is driven exclusively by native actor and world lifecycle callbacks.
 * The implementation never searches or iterates the global UObject array.
 */
#include "ReplayObserver.h"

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

#include "plugin_helpers.h"
#include "ReplayNativeBindings.h"
#include "ReplayCompletionPresentation.h"

#include "Chimera_classes.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace
{
    constexpr char StationClassName[] = "BP_EngineControlStation_Sequencer_C";
    constexpr char AccessPanelClassName[] = "BP_ForgottenEngine_EntryTerminal_C";
    constexpr char ChildTimelineClassPrefix[] = "BP_MainEngine_Event_WavE_";
    constexpr char ChildSequenceNames[][48] =
    {
        "LS_FE_MainEngineActivation_Wave_1",
        "LS_FE_MainEngineActivation_Wave_2",
        "LS_FE_MainEngineActivation_Wave_3"
    };
}

/** Returns the singleton used by ModLoader's C-style lifecycle callbacks. */
ReplayObserver& ReplayObserver::Instance()
{
    static ReplayObserver observer;
    return observer;
}

/** Registers read-only actor and world lifecycle notifications. */
bool ReplayObserver::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr)
    {
        return false;
    }

    self_ = self;
    if (self_->hooks->Actors != nullptr)
    {
        self_->hooks->Actors->RegisterOnActorBeginPlay(HandleActorBeginPlay);
    }

    if (self_->hooks->World != nullptr)
    {
        self_->hooks->World->RegisterOnWorldBeginPlay(HandleWorldBeginPlay);
        self_->hooks->World->RegisterOnBeforeWorldEndPlay(HandleWorldEndPlay);
        self_->hooks->World->RegisterOnSaveLoaded(HandleSaveLoaded);
        self_->hooks->World->RegisterOnExperienceLoadComplete(HandleExperienceLoadComplete);
    }

    LOG_INFO("Replay: controlled ordinary-spawner proof armed for one eligible loaded world");
    return true;
}

/** Unregisters callback entry points before clearing the live plugin interface. */
void ReplayObserver::Shutdown()
{
    if (self_ != nullptr && self_->hooks != nullptr)
    {
        if (self_->hooks->Actors != nullptr)
        {
            self_->hooks->Actors->UnregisterOnActorBeginPlay(HandleActorBeginPlay);
        }

        if (self_->hooks->World != nullptr)
        {
            self_->hooks->World->UnregisterOnWorldBeginPlay(HandleWorldBeginPlay);
            self_->hooks->World->UnregisterOnBeforeWorldEndPlay(HandleWorldEndPlay);
            self_->hooks->World->UnregisterOnSaveLoaded(HandleSaveLoaded);
            self_->hooks->World->UnregisterOnExperienceLoadComplete(HandleExperienceLoadComplete);
        }
    }

    self_ = nullptr;
}

/** Observes the actor at ModLoader's AActor::BeginPlay callback boundary. */
void ReplayObserver::HandleActorBeginPlay(void* actor)
{
    if (actor != nullptr)
    {
        Instance().ObserveActor(static_cast<SDK::AActor*>(actor));
    }
}

/** Records the world entry boundary without enumerating actors. */
void ReplayObserver::HandleWorldBeginPlay(SDK::UWorld* world)
{
    Logf("world BeginPlay=%s", world != nullptr ? world->GetName().c_str() : "<null>");
}

/** Records world teardown before its pointer can outlive the callback. */
void ReplayObserver::HandleWorldEndPlay(SDK::UWorld* world, const char* worldName)
{
    ReplayCompletionPresentation::ClearWorld(world);
    ReplayNativeBindings::CancelSaveLoadRearm(world);
    Logf("world EndPlay=%s", worldName != nullptr ? worldName : "<unknown>");
}

/** Marks the save-loaded world for completed-save admission after experience initialization. */
void ReplayObserver::HandleSaveLoaded()
{
    ReplayCompletionPresentation::ClearForSaveLoad();
    WriteLine("save-loaded boundary; FE ordinary-spawner proof request marked pending");
    ReplayNativeBindings::MarkSaveLoadRearmPending();
}

/** Consumes the matching save-load request after experience initialization. */
void ReplayObserver::HandleExperienceLoadComplete()
{
    ReplayNativeBindings::StartPendingSaveLoadRearm();
}

/** Filters one callback object by direct class identity and reports only target actors. */
void ReplayObserver::ObserveActor(SDK::AActor* actor)
{
    if (self_ == nullptr || self_->hooks == nullptr || actor->Class == nullptr)
    {
        return;
    }

    ReplayNativeBindings::ObserveFacilitySpawnerBeginPlay(actor);
    ReplayNativeBindings::ObserveFacilityTimelineBeginPlay(actor);

    const std::string className = actor->Class->GetName();
    if (className == StationClassName)
    {
        ObserveStation(actor, className);
        return;
    }

    if (className == AccessPanelClassName)
    {
        ObserveAccessPanel(actor, className);
        return;
    }

    if (className.find(ChildTimelineClassPrefix) == 0)
    {
        ObserveChildTimeline(actor, className);
    }
}

/** Reports the placed station's sequence and current interaction state. */
void ReplayObserver::ObserveStation(SDK::AActor* station, const std::string& className)
{
    const std::string actorName = station->GetFullName();
    const std::string parentSequenceName = ReadObjectName(station, "LevelSequenceAsset");
    Logf("station AActor::BeginPlay callback class=%s actor=%s parent-asset=%s", className.c_str(), actorName.c_str(),
        parentSequenceName.empty() ? "<unavailable>" : parentSequenceName.c_str());
    ReportCurrentWorldMatch(station, "station");
    WritePropertyLine(station, "State", "native State");
    WritePropertyLine(station, "LoadedState", "Blueprint LoadedState");
    WritePropertyLine(station, "CurrentState", "native timeline CurrentState");
    WritePropertyLine(station, "bWasActivated", "bWasActivated");
    WritePropertyLine(station, "bIsLoading", "bIsLoading");
    WritePropertyLine(station, "bSkipFightSequence", "bSkipFightSequence");
    WritePropertyLine(station, "bDebugSkipCombat", "bDebugSkipCombat");
    WritePropertyLine(station, "ItemNeededToUnlock", "station ItemNeededToUnlock");
    WritePropertyLine(station, "CurrentlyInteractingActor", "CurrentlyInteractingActor");
    WritePropertyLine(station, "Default_Lights_DL", "Default_Lights_DL reference");
    WritePropertyLine(station, "StartingEngine_Lights_DL", "StartingEngine_Lights_DL reference");
    WritePropertyLine(station, "ActiveLightDL", "ActiveLightDL reference");
    WritePropertyLine(station, "Alarm_Lights_DL", "Alarm_Lights_DL reference");
    ObserveSpawnerArray(station, "RegisteredSpawners", "parent registered");
    ObserveSpawnerArray(station, "ActiveSpawners", "parent active");
    WriteLine("interaction predicate omitted: the available player context and Blueprint override are not safely supplied here");
    WriteLine("checkpoint and private encounter cleanup queue are not exposed by the supported reflected surface");
}

/** Reports the exact exterior panel identity and its unchanged native transaction fields. */
void ReplayObserver::ObserveAccessPanel(SDK::AActor* panel, const std::string& className)
{
    Logf("exterior panel BeginPlay class=%s actor=%s", className.c_str(), panel->GetFullName().c_str());
    ReportCurrentWorldMatch(panel, "exterior panel");
    WritePropertyLine(panel, "ItemNeededToUnlock", "panel ItemNeededToUnlock");
    WritePropertyLine(panel, "bWasActivated", "panel bWasActivated");
    WritePropertyLine(panel, "State", "panel State");
    WritePropertyLine(panel, "Recipe", "panel Recipe");
    WriteLine("panel interaction and Power Cell transaction are observed only; Replay does not modify them");
}

/** Reports a child timeline only when its live asset is one of the three authored waves. */
void ReplayObserver::ObserveChildTimeline(SDK::AActor* timeline, const std::string& className)
{
    const std::string sequenceName = ReadObjectName(timeline, "LevelSequenceAsset");
    bool isKnownSequence = false;
    for (const char* childSequenceName : ChildSequenceNames)
    {
        if (sequenceName == childSequenceName)
        {
            isKnownSequence = true;
            break;
        }
    }

    if (!isKnownSequence)
    {
        return;
    }

    SDK::AActor* owner = timeline->GetOwner();
    const std::string ownerName = owner != nullptr ? owner->GetFullName() : "<none>";
    Logf("child timeline BeginPlay class=%s actor=%s owner=%s asset=%s", className.c_str(),
        timeline->GetFullName().c_str(), ownerName.c_str(), sequenceName.c_str());
    ReportCurrentWorldMatch(timeline, "child timeline");
    WritePropertyLine(timeline, "CurrentState", "child CurrentState");
    WritePropertyLine(timeline, "bSkipFightSequence", "child bSkipFightSequence");
    WritePropertyLine(timeline, "EventVolume", "child EventVolume");
    ObserveSpawnerArray(timeline, "RegisteredSpawners", "child registered");
    ObserveSpawnerArray(timeline, "ActiveSpawners", "child active");
}

/** Reports the target timeline's direct authored spawner membership without a world search. */
void ReplayObserver::ObserveSpawnerArray(SDK::AActor* timeline, const char* propertyName, const char* label)
{
    PluginPropertyHandle property = FindProperty(timeline, propertyName);
    if (property == nullptr || self_->hooks->ObjectProperties->GetPropertyKind(property) != PluginPropertyKind::Array)
    {
        Logf("%s spawner array unavailable", label);
        return;
    }

    void* rawArray = self_->hooks->ObjectProperties->GetPropertyRawPtr(timeline, property);
    if (rawArray == nullptr || self_->hooks->ObjectProperties->GetPropertySize(property) != sizeof(UC::TArray<SDK::ACrAISpawner*>))
    {
        Logf("%s spawner array layout mismatch", label);
        return;
    }

    const auto* spawners = static_cast<const UC::TArray<SDK::ACrAISpawner*>*>(rawArray);
    Logf("%s spawners=%d", label, spawners->Num());
    for (int index = 0; index < spawners->Num(); ++index)
    {
        SDK::ACrAISpawner* spawner = spawners->operator[](index);
        if (spawner != nullptr)
        {
            Logf("%s spawner[%d]=%s", label, index, spawner->GetFullName().c_str());
        }
    }
}

/** Resolves an actor's world using its native level relationship and a direct reflected property. */
SDK::UWorld* ReplayObserver::ResolveActorWorld(SDK::AActor* actor) const
{
    if (actor == nullptr)
    {
        return nullptr;
    }

    SDK::ULevel* level = actor->GetLevel();
    void* world = nullptr;
    if (level == nullptr || !ReadObject(level, "OwningWorld", &world))
    {
        return nullptr;
    }

    return static_cast<SDK::UWorld*>(world);
}

/** Compares the supplied actor's world with GWorld without invoking net-mode discovery. */
void ReplayObserver::ReportCurrentWorldMatch(SDK::AActor* actor, const char* label) const
{
    if (self_ == nullptr || self_->hooks == nullptr || self_->hooks->Engine == nullptr)
    {
        Logf("%s world comparison unavailable: ModLoader engine interface missing", label);
        return;
    }

    const PluginSdkGlobals* globals = self_->hooks->Engine->GetSdkGlobals();
    if (globals == nullptr || globals->gworld == 0)
    {
        Logf("%s current-world-match unavailable: GWorld binding missing", label);
        return;
    }

    SDK::UWorld* actorWorld = ResolveActorWorld(actor);
    SDK::UWorld* currentWorld = *reinterpret_cast<SDK::UWorld**>(globals->gworld);
    if (actorWorld == nullptr || currentWorld == nullptr)
    {
        Logf("%s current-world-match unavailable: actor world or GWorld is null", label);
        return;
    }

    const bool isCurrentWorld = actorWorld == currentWorld;
    Logf("%s current-world-match=%s; net mode omitted", label, isCurrentWorld ? "yes" : "no");
}

/** Prints a reflected scalar or object property, omitting unsupported container formats. */
void ReplayObserver::WritePropertyLine(void* object, const char* propertyName, const char* label) const
{
    PluginPropertyHandle property = FindProperty(object, propertyName);
    if (property == nullptr)
    {
        return;
    }

    const PluginPropertyKind kind = self_->hooks->ObjectProperties->GetPropertyKind(property);
    bool boolValue = false;
    int64_t integerValue = 0;
    double floatingPoint = 0.0;
    if (kind == PluginPropertyKind::Bool && self_->hooks->ObjectProperties->GetBoolProperty(object, property, &boolValue))
    {
        Logf("%s=%s", label, boolValue ? "true" : "false");
        return;
    }

    if (kind == PluginPropertyKind::Int && self_->hooks->ObjectProperties->GetIntProperty(object, property, &integerValue))
    {
        Logf("%s=%lld", label, static_cast<long long>(integerValue));
        return;
    }

    if (kind == PluginPropertyKind::Float && self_->hooks->ObjectProperties->GetFloatProperty(object, property, &floatingPoint))
    {
        Logf("%s=%.3f", label, floatingPoint);
        return;
    }

    if (kind == PluginPropertyKind::Enum && ReadEnumProperty(object, property, &integerValue))
    {
        Logf("%s=%lld", label, static_cast<long long>(integerValue));
        return;
    }

    if (kind == PluginPropertyKind::Object)
    {
        void* referencedObject = nullptr;
        if (self_->hooks->ObjectProperties->GetObjectProperty(object, property, &referencedObject))
        {
            const std::string referenceName = referencedObject != nullptr
                ? static_cast<SDK::UObject*>(referencedObject)->GetFullName()
                : "<null>";
            Logf("%s=%s", label, referenceName.c_str());
            return;
        }
    }

    Logf("%s unsupported reflected type", label);
}

/** Resolves one property by walking only the supplied object's reflected class hierarchy. */
PluginPropertyHandle ReplayObserver::FindProperty(void* object, const char* propertyName) const
{
    if (self_ == nullptr || self_->hooks == nullptr || self_->hooks->ObjectProperties == nullptr || object == nullptr)
    {
        return nullptr;
    }

    return self_->hooks->ObjectProperties->FindPropertyOnObject(object, propertyName);
}

/** Reads a direct reflected object reference from the supplied live object. */
bool ReplayObserver::ReadObject(void* object, const char* propertyName, void** value) const
{
    PluginPropertyHandle property = FindProperty(object, propertyName);
    return property != nullptr && self_->hooks->ObjectProperties->GetObjectProperty(object, property, value);
}

/** Formats a direct reflected object reference without retaining it. */
std::string ReplayObserver::ReadObjectName(void* object, const char* propertyName) const
{
    void* referencedObject = nullptr;
    if (!ReadObject(object, propertyName, &referencedObject) || referencedObject == nullptr)
    {
        return {};
    }

    return static_cast<SDK::UObject*>(referencedObject)->GetName();
}

/** Reads a reflected enum storage value using its declared property width. */
bool ReplayObserver::ReadEnumProperty(void* object, PluginPropertyHandle property, int64_t* value) const
{
    if (object == nullptr || property == nullptr || value == nullptr)
    {
        return false;
    }

    const size_t size = self_->hooks->ObjectProperties->GetPropertySize(property);
    void* raw = self_->hooks->ObjectProperties->GetPropertyRawPtr(object, property);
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
void ReplayObserver::WriteLine(const char* line)
{
    LOG_INFO("Replay: %s", line);
}

/** Formats one targeted diagnostic line without retaining a logging sink. */
void ReplayObserver::Logf(const char* format, ...)
{
    char line[1024] = {};
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    WriteLine(line);
}
