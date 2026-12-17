/** Declares allocation-free Debug timing scopes for Replay's external entry points. */
#pragma once

#ifdef _DEBUG

#include <atomic>
#include <cstdint>

struct IPluginSelf;

namespace Replay
{
/** Assigns stable slots to each loader callback, exported lifecycle entry, and native detour.
 * Reported entry point durations are inclusive; nested entry points overlap and must not be
 * summed as a non-overlapping total. Native detour Replay time excludes measured trampoline calls.
 */
class DebugPerformanceInstrumentation final
{
public:
    enum class EntryPoint : std::uint8_t
    {
        PluginLoadHooks,
        GetPluginInfo,
        GetPluginWireInfo,
        PluginInit,
        PluginShutdown,
        ConfigChanged,
        WorldBeginPlay,
        WorldEndPlay,
        SaveLoaded,
        ExperienceLoadComplete,
        EngineTick,
        ActorBeginPlay,
        PlayerJoined,
        PlayerLeft,
        LoadPlayerCharacterDataDetour,
        GetCharacterPlayerSaveDataDetour,
        PreLoginAsyncDetour,
        NetConnectionCleanUpDetour,
        TimelineEventOnPlayDetour,
        TimelineEventOnCompletedDetour,
        OnCompletedDetour,
        FlowExecuteDetour,
        FlowDeactivateDetour,
        WaitFlowEventExecuteDetour,
        HasRequiredCardDetour,
        SetRadiationLevelDetour,
        PopupExecuteDetour,
        ShowInfoPopupWindowDetour,
        NetworkClientReady,
        NetworkServerReady,
        NetworkMessageReceived,
        RenderRegenerationNotice,
        GameplayCompletionEngineShutdown,
        CompletionPresentationEngineShutdown,
        Count
    };

    /** Holds one completed interval for an entry point and supports concurrent sample updates. */
    struct Aggregate final
    {
        struct Totals final
        {
            std::uint64_t calls = 0;
            std::uint64_t replayNanoseconds = 0;
            std::uint64_t originalNanoseconds = 0;
            std::uint64_t totalNanoseconds = 0;
            std::uint64_t maximumReplayNanoseconds = 0;
            std::uint64_t maximumOriginalNanoseconds = 0;
            std::uint64_t maximumTotalNanoseconds = 0;
        };

        /** Adds one invocation without allocating or taking a blocking lock. */
        void Add(std::uint64_t replayNanoseconds, std::uint64_t originalNanoseconds,
            std::uint64_t totalNanoseconds) noexcept;

        /** Drains one quiescent reporting interval and returns its totals. */
        Totals Drain() noexcept;

    private:
        std::atomic<std::uint64_t> _calls{0};
        std::atomic<std::uint64_t> _replayNanoseconds{0};
        std::atomic<std::uint64_t> _originalNanoseconds{0};
        std::atomic<std::uint64_t> _totalNanoseconds{0};
        std::atomic<std::uint64_t> _maximumReplayNanoseconds{0};
        std::atomic<std::uint64_t> _maximumOriginalNanoseconds{0};
        std::atomic<std::uint64_t> _maximumTotalNanoseconds{0};
    };

    /** Initializes measurement before loader metadata queries and attaches a supplied logger once. */
    static void Start(IPluginSelf* self);

    /** Measures one inclusive invocation, including all early return paths. */
    class Scope final
    {
    public:
        explicit Scope(EntryPoint entryPoint) noexcept;
        ~Scope();
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;

        /** Measures one original native trampoline call, excluding it from Replay processing. */
        class ForwardedCall final
        {
        public:
            explicit ForwardedCall(Scope& parent) noexcept;
            ~ForwardedCall();
            ForwardedCall(const ForwardedCall&) = delete;
            ForwardedCall& operator=(const ForwardedCall&) = delete;

        private:
            Scope& _parent;
            std::uint64_t _startedNanoseconds;
            bool _active;
        };

        /** Returns a scoped timer for an original native trampoline invocation. */
        ForwardedCall Forwarded() noexcept;

        /** Flushes all completed samples after this lifecycle callback is recorded. */
        void FlushAfterExit(const char* boundary) noexcept;

        /** Stops new measurements, flushes, and retires the logger after plugin shutdown. */
        void ShutdownAfterExit() noexcept;

    private:
        friend class ForwardedCall;
        EntryPoint _entryPoint;
        std::uint64_t _startedNanoseconds;
        std::uint64_t _originalNanoseconds = 0;
        const char* _boundary = nullptr;
        bool _active = false;
        bool _shutdown = false;
    };
};
}

#define REPLAY_PERF_SCOPE(entryPoint) \
    Replay::DebugPerformanceInstrumentation::Scope replayPerformanceScope{entryPoint}
#define REPLAY_PERF_FLUSH_AFTER_EXIT(boundary) \
    replayPerformanceScope.FlushAfterExit(boundary)
#define REPLAY_PERF_SHUTDOWN_AFTER_EXIT() \
    replayPerformanceScope.ShutdownAfterExit()
#define REPLAY_PERF_FORWARD(scope, expression) \
    do { auto replayForwardedCall = (scope).Forwarded(); expression; } while (false)

#else

#define REPLAY_PERF_SCOPE(entryPoint)
#define REPLAY_PERF_FLUSH_AFTER_EXIT(boundary)
#define REPLAY_PERF_SHUTDOWN_AFTER_EXIT()
#define REPLAY_PERF_FORWARD(scope, expression) do { expression; } while (false)

#endif
