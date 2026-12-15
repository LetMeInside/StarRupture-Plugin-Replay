/** Declares session-scoped synchronization of authoritative playthrough state. */
#pragma once

#include "Services/Presentation/CompletionPresentationProtocol.h"

struct IPluginSelf;

namespace SDK
{
    class UWorld;
}

namespace Replay
{
enum class GameplayAuthorityMode;

class CompletionPresentationNetwork final
{
public:
    /** Stores the borrowed network interface and registers the Client state receiver. */
    static bool Initialize(IPluginSelf* self);

    /** Starts a world-scoped state session after native experience initialization. */
    static bool BeginSession(SDK::UWorld* world, GameplayAuthorityMode mode,
        CompletionMessageClassification initialClassification);

    /** Ends the matching world session and clears remote state. */
    static void EndSession(SDK::UWorld* world);

    /** Clears remote state when the existing connection readiness API reports disconnect. */
    static void ObserveConnectionState(SDK::UWorld* world, GameplayAuthorityMode mode);

    /** Publishes presentation availability after a configuration change. */
    static void PublishConfigurationState(SDK::UWorld* world,
        CompletionMessageClassification currentClassification);

    /** Reads local authority state or the current ready server's synchronized state. */
    static CompletionMessageClassification ReadClassification(
        SDK::UWorld* world, GameplayAuthorityMode mode);

    /** Updates and broadcasts an authoritative state change. */
    static bool SetAuthoritativeClassification(SDK::UWorld* world,
        CompletionMessageClassification classification);

    /** Publishes each confirmed regeneration, even when the classification is unchanged. */
    static bool PublishSuccessfulRegeneration(SDK::UWorld* world);

    /** Unregisters lifecycle callbacks, receiver and all retained state. */
    static void Shutdown();
};
}
