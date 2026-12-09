/** Declares the ModLoader event registrations and routing entry points. */
#pragma once

struct IPluginSelf;

namespace SDK
{
    class UWorld;
}

namespace Replay
{
/** Owns Replay's process-lifetime event registrations and synchronous dispatch. */
class FacilityEventBridge final
{
public:
    /** Returns the singleton used by the loader callback entry points. */
    static FacilityEventBridge& Instance();

    /** Registers the callbacks using the supplied loader interface. */
    bool Initialize(IPluginSelf* self);

    /** Unregisters the same entry points before releasing the loader interface. */
    void Shutdown();

private:
    /** Passes the callback-supplied actor to the observer without retaining it. */
    /** @param actor Actor whose original native BeginPlay has just returned. */
    static void HandleActorBeginPlay(void* actor);

    /** Reports world startup without enumerating actors. */
    /** @param world World whose BeginPlay callback is being reported. */
    static void HandleWorldBeginPlay(SDK::UWorld* world);

    /** Cancels world-local reset admission before reporting teardown. */
    /** @param world Ending world; intentionally not retained or inspected. */
    /** @param worldName Stable name supplied by ModLoader for the ending world. */
    static void HandleWorldEndPlay(SDK::UWorld* world, const char* worldName);

    /** Marks the save-loaded world for a later completed-facility admission check. */
    static void HandleSaveLoaded();

    /** Evaluates save-load admission after experience initialization. */
    static void HandleExperienceLoadComplete();

    /** Samples FE1 occupancy, then advances cooldowns and retries eligible admission. */
    static void HandleEngineTick(float deltaSeconds);

    /** Advances armed cooldowns and dispatches one attempt at a current safe opportunity. */
    static void ProcessRegenerationCooldowns(SDK::UWorld* world);

    /** Accumulates deltaSeconds and opens observations after one second; invalid deltas do not advance it.
     * @param deltaSeconds Engine-provided elapsed time for this rendered callback.
     * @return True when the shared observation interval is due.
     */
    bool ShouldRunBoundedObservations(float deltaSeconds);

    /** Schedules one early observation after a world, save or experience boundary. */
    void RequestImmediateObservation();

    /** Reports a supplied world name using the existing bounded observation buffer. */
    static void LogWorldBoundary(const char* format, const char* worldName);

    IPluginSelf* _self = nullptr;
    double _observationElapsedSeconds = 1.0;
};
}
