/** Declares the existing save-load and world-teardown transitions for a facility. */
#pragma once

struct IPluginSelf;

namespace SDK
{
    class UWorld;
}

namespace Replay
{
struct FacilityRuntimeState;

/** Describes the outcome of marking one facility for save-load evaluation. */
enum class SaveLoadAdmission
{
    OrdinaryAttempted,
    FinaleAttempted,
    Pending,
    WorldUnavailable
};

/** Applies load transitions to a single facility state without owning callbacks. */
class FacilityLifecycle final
{
public:
    /** Accepts the existing loader runtime interfaces before configuration and callbacks. */
    static bool InitializeRuntime(IPluginSelf* self);

    /** Borrows the active loader interface for the current plugin load. */
    static IPluginSelf* RuntimeSelf();

    /** Cancels facility state and retires the gameplay hook before clearing the runtime interface. */
    static void ShutdownRuntime();

    /** Marks a new request unless this world has already attempted either reset. */
    static SaveLoadAdmission MarkSaveLoaded(FacilityRuntimeState& state, SDK::UWorld* currentWorld);

    /** Consumes the pending flag and borrowed world at the existing evaluation boundary. */
    static void ConsumeSaveLoad(FacilityRuntimeState& state);

    /** Clears only matching world state, or all admission state if world is null. */
    static void Cancel(FacilityRuntimeState& state, SDK::UWorld* world);

private:
    static IPluginSelf* _runtimeSelf;
};
}
