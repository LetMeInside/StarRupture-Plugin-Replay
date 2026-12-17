/** Implements bounded-overhead Debug measurements for external Replay entry points. */
#ifdef _DEBUG

#include "DebugPerformanceInstrumentation.h"

#include "plugin_interface.h"

#include <array>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <thread>

namespace Replay
{
namespace
{
using Clock = std::chrono::steady_clock;
using Measurement = DebugPerformanceInstrumentation;
using EntryPoint = Measurement::EntryPoint;
constexpr std::uint64_t ReportIntervalNanoseconds = 5'000'000'000ULL;
constexpr std::uint64_t ReporterClosedBit = std::uint64_t{1} << 63;
constexpr std::uint64_t ReporterCountMask = ~ReporterClosedBit;
constexpr std::size_t EntryPointCount = static_cast<std::size_t>(EntryPoint::Count);

enum class Lifecycle : std::uint8_t
{
    Dormant,
    Active,
    Closing,
    Retired
};

constexpr const char* EntryPointNames[EntryPointCount] =
{
    "OnPluginLoadHooks",
    "GetPluginInfo",
    "GetPluginWireInfo",
    "PluginInit",
    "PluginShutdown",
    "ReplayConfig::OnConfigChanged",
    "FacilityEventBridge::HandleWorldBeginPlay",
    "FacilityEventBridge::HandleWorldEndPlay",
    "FacilityEventBridge::HandleSaveLoaded",
    "FacilityEventBridge::HandleExperienceLoadComplete",
    "FacilityEventBridge::HandleEngineTick",
    "FacilityEventBridge::HandleActorBeginPlay",
    "FE1VacancyOccupancyProvider::HandlePlayerJoined",
    "FE1VacancyOccupancyProvider::HandlePlayerLeft",
    "PlayerRestorationService::LoadPlayerCharacterDataDetour",
    "PlayerRestorationService::GetCharacterPlayerSaveDataDetour",
    "PlayerRestorationService::PreLoginAsyncDetour",
    "PlayerRestorationService::NetConnectionCleanUpDetour",
    "FE1Finale::TimelineEventOnPlayDetour",
    "FE1Finale::TimelineEventOnCompletedDetour",
    "GameplayCompletionService::OnCompletedDetour",
    "GameplayCompletionService::FlowExecuteDetour",
    "GameplayCompletionService::FlowDeactivateDetour",
    "GameplayCompletionService::WaitFlowEventExecuteDetour",
    "KeycardInterception::HasRequiredCardDetour",
    "RadiationProtectionService::SetRadiationLevelDetour",
    "CompletionPresentation::PopupExecuteDetour",
    "CompletionPresentation::ShowInfoPopupWindowDetour",
    "CompletionPresentationNetwork::OnClientReady",
    "CompletionPresentationNetwork::OnServerReady",
    "CompletionPresentationNetwork::OnServerMessage",
    "CompletionPresentationNetwork::RenderRegenerationNotice",
    "GameplayCompletionService::EngineShutdownCallback",
    "CompletionPresentation::EngineShutdownCallback"
};

constexpr bool NativeDetours[EntryPointCount] =
{
    false, false, false, false, false, false, false, false, false, false, false, false,
    false, false,
    true, true, true, true, true, true, true, true, true, true, true, true, true, true,
    false, false, false, false, false, false
};

struct IntervalBank final
{
    std::atomic<std::uint32_t> writers{0};
    Measurement::Aggregate aggregate{};
};

struct EntryBanks final
{
    IntervalBank intervals[2]{};
};

struct InstrumentationState final
{
    std::array<EntryBanks, EntryPointCount> entries{};
    std::atomic<unsigned int> activeInterval{0};
    std::atomic<std::uint64_t> activeScopes{0};
    std::atomic<Lifecycle> lifecycle{Lifecycle::Dormant};
    std::atomic<bool> shutdownFlushPending{false};
    std::atomic<IPluginSelf*> loggerSelf{nullptr};
    /** High bit closes logger leases; lower bits count reporters already using the logger. */
    std::atomic<std::uint64_t> reporterState{0};
    std::mutex reportMutex;
    Clock::time_point lastReport = Clock::now();
};

struct PendingReport final
{
    Measurement::Aggregate::Totals totals{};
    bool present = false;
};

InstrumentationState& State()
{
    static InstrumentationState state{};
    return state;
}

std::uint64_t NowNanoseconds() noexcept
{
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
        Clock::now().time_since_epoch()).count());
}

void UpdateMaximum(std::atomic<std::uint64_t>& target, std::uint64_t value) noexcept
{
    std::uint64_t maximum = target.load(std::memory_order_relaxed);
    while (value > maximum && !target.compare_exchange_weak(maximum, value,
        std::memory_order_relaxed, std::memory_order_relaxed))
    {
    }
}

void Record(InstrumentationState& state, EntryPoint entryPoint,
    std::uint64_t replayNanoseconds, std::uint64_t originalNanoseconds,
    std::uint64_t totalNanoseconds) noexcept
{
    const std::size_t index = static_cast<std::size_t>(entryPoint);
    for (;;)
    {
        const unsigned int active = state.activeInterval.load(std::memory_order_acquire);
        IntervalBank& bank = state.entries[index].intervals[active];
        bank.writers.fetch_add(1, std::memory_order_acq_rel);
        if (state.activeInterval.load(std::memory_order_acquire) != active)
        {
            bank.writers.fetch_sub(1, std::memory_order_release);
            continue;
        }

        // A bank writer performs atomics only and never calls user, engine, or logger code.
        bank.aggregate.Add(replayNanoseconds, originalNanoseconds, totalNanoseconds);
        bank.writers.fetch_sub(1, std::memory_order_release);
        return;
    }
}

IPluginSelf* AcquireLogger(InstrumentationState& state) noexcept
{
    IPluginSelf* self = state.loggerSelf.load(std::memory_order_acquire);
    if (self == nullptr)
    {
        return nullptr;
    }

    std::uint64_t reporterState = state.reporterState.load(std::memory_order_acquire);
    for (;;)
    {
        if ((reporterState & ReporterClosedBit) != 0
            || (reporterState & ReporterCountMask) == ReporterCountMask)
        {
            return nullptr;
        }
        if (state.reporterState.compare_exchange_weak(reporterState, reporterState + 1,
            std::memory_order_acq_rel, std::memory_order_acquire))
        {
            break;
        }
    }

    if (state.loggerSelf.load(std::memory_order_acquire) != self)
    {
        state.reporterState.fetch_sub(1, std::memory_order_release);
        return nullptr;
    }
    if (self->logger == nullptr || self->logger->Info == nullptr)
    {
        state.reporterState.fetch_sub(1, std::memory_order_release);
        return nullptr;
    }
    return self;
}

void RetireIfQuiescent(InstrumentationState& state) noexcept
{
    const std::uint64_t reporters = state.reporterState.load(std::memory_order_acquire);
    if ((reporters & ReporterClosedBit) != 0
        && (reporters & ReporterCountMask) == 0
        && state.activeScopes.load(std::memory_order_acquire) == 0)
    {
        state.loggerSelf.store(nullptr, std::memory_order_release);
        state.lifecycle.store(Lifecycle::Retired, std::memory_order_release);
    }
}

void ReleaseLogger(InstrumentationState& state) noexcept
{
    const std::uint64_t previous = state.reporterState.fetch_sub(1, std::memory_order_acq_rel);
    if ((previous & ReporterClosedBit) != 0
        && (previous & ReporterCountMask) == 1)
    {
        RetireIfQuiescent(state);
    }
}

void CloseLoggerLeases(InstrumentationState& state) noexcept
{
    state.reporterState.fetch_or(ReporterClosedBit, std::memory_order_acq_rel);
    RetireIfQuiescent(state);
}

void WriteReport(IPluginSelf* self, const char* function, double intervalSeconds,
    const Measurement::Aggregate::Totals& totals, bool nativeDetour,
    const char* boundary)
{
    if (self == nullptr || self->logger == nullptr || self->logger->Info == nullptr)
    {
        return;
    }

    const double calls = static_cast<double>(totals.calls);
    const double replayTotalMs = static_cast<double>(totals.replayNanoseconds) / 1'000'000.0;
    const double originalTotalMs = static_cast<double>(totals.originalNanoseconds) / 1'000'000.0;
    const double totalMs = static_cast<double>(totals.totalNanoseconds) / 1'000'000.0;
    const double replayMaximumMs = static_cast<double>(totals.maximumReplayNanoseconds) / 1'000'000.0;
    const double originalMaximumMs = static_cast<double>(totals.maximumOriginalNanoseconds) / 1'000'000.0;
    const double maximumMs = static_cast<double>(totals.maximumTotalNanoseconds) / 1'000'000.0;
    char line[1024]{};
    if (nativeDetour)
    {
        std::snprintf(line, sizeof(line),
            "Replay: performance measurement: function = %s, timingScope = inclusive, intervalSeconds = %.3f, calls = %llu, replayTotalMs = %.3f, replayAverageMs = %.3f, replayMaximumMs = %.3f, originalTotalMs = %.3f, originalAverageMs = %.3f, originalMaximumMs = %.3f, totalMs = %.3f, averageMs = %.3f, maximumMs = %.3f%s%s",
            function, intervalSeconds, static_cast<unsigned long long>(totals.calls),
            replayTotalMs, replayTotalMs / calls, replayMaximumMs,
            originalTotalMs, originalTotalMs / calls, originalMaximumMs,
            totalMs, totalMs / calls, maximumMs,
            boundary != nullptr ? ", boundary = " : "", boundary != nullptr ? boundary : "");
    }
    else
    {
        std::snprintf(line, sizeof(line),
            "Replay: performance measurement: function = %s, timingScope = inclusive, intervalSeconds = %.3f, calls = %llu, totalMs = %.3f, averageMs = %.3f, maximumMs = %.3f%s%s",
            function, intervalSeconds, static_cast<unsigned long long>(totals.calls),
            totalMs, totalMs / calls, maximumMs,
            boundary != nullptr ? ", boundary = " : "", boundary != nullptr ? boundary : "");
    }

    self->logger->Info(self, "%s", line);
}

void Flush(const char* boundary, bool dueOnly, bool closeAfter)
{
    InstrumentationState& state = State();
    IPluginSelf* self = AcquireLogger(state);
    if (self == nullptr)
    {
        if (closeAfter)
        {
            CloseLoggerLeases(state);
        }
        return;
    }

    std::unique_lock<std::mutex> reportLock(state.reportMutex, std::defer_lock);
    if (dueOnly)
    {
        if (!reportLock.try_lock())
        {
            ReleaseLogger(state);
            return;
        }
    }
    else
    {
        reportLock.lock();
    }

    const Clock::time_point now = Clock::now();
    if (dueOnly && std::chrono::duration_cast<std::chrono::nanoseconds>(
        now - state.lastReport).count() < static_cast<std::int64_t>(ReportIntervalNanoseconds))
    {
        reportLock.unlock();
        ReleaseLogger(state);
        return;
    }

    const auto oldReport = state.lastReport;
    const unsigned int previous = state.activeInterval.load(std::memory_order_relaxed);
    const unsigned int next = 1U - previous;
    state.activeInterval.store(next, std::memory_order_release);
    for (const EntryBanks& entry : state.entries)
    {
        while (entry.intervals[previous].writers.load(std::memory_order_acquire) != 0)
        {
            std::this_thread::yield();
        }
    }

    std::array<PendingReport, EntryPointCount> reports{};
    for (std::size_t index = 0; index < EntryPointCount; ++index)
    {
        reports[index].totals = state.entries[index].intervals[previous].aggregate.Drain();
        reports[index].present = reports[index].totals.calls != 0;
    }
    state.lastReport = now;
    reportLock.unlock();

    const double intervalSeconds = std::chrono::duration<double>(now - oldReport).count();
    for (std::size_t index = 0; index < EntryPointCount; ++index)
    {
        if (reports[index].present)
        {
            WriteReport(self, EntryPointNames[index], intervalSeconds,
                reports[index].totals, NativeDetours[index], boundary);
        }
    }
    ReleaseLogger(state);

    if (closeAfter)
    {
        CloseLoggerLeases(state);
    }
}
}

void DebugPerformanceInstrumentation::Aggregate::Add(std::uint64_t replayNanoseconds,
    std::uint64_t originalNanoseconds, std::uint64_t totalNanoseconds) noexcept
{
    _calls.fetch_add(1, std::memory_order_relaxed);
    _replayNanoseconds.fetch_add(replayNanoseconds, std::memory_order_relaxed);
    _originalNanoseconds.fetch_add(originalNanoseconds, std::memory_order_relaxed);
    _totalNanoseconds.fetch_add(totalNanoseconds, std::memory_order_relaxed);
    UpdateMaximum(_maximumReplayNanoseconds, replayNanoseconds);
    UpdateMaximum(_maximumOriginalNanoseconds, originalNanoseconds);
    UpdateMaximum(_maximumTotalNanoseconds, totalNanoseconds);
}

DebugPerformanceInstrumentation::Aggregate::Totals
DebugPerformanceInstrumentation::Aggregate::Drain() noexcept
{
    Totals totals{};
    totals.calls = _calls.exchange(0, std::memory_order_relaxed);
    totals.replayNanoseconds = _replayNanoseconds.exchange(0, std::memory_order_relaxed);
    totals.originalNanoseconds = _originalNanoseconds.exchange(0, std::memory_order_relaxed);
    totals.totalNanoseconds = _totalNanoseconds.exchange(0, std::memory_order_relaxed);
    totals.maximumReplayNanoseconds = _maximumReplayNanoseconds.exchange(0, std::memory_order_relaxed);
    totals.maximumOriginalNanoseconds = _maximumOriginalNanoseconds.exchange(0, std::memory_order_relaxed);
    totals.maximumTotalNanoseconds = _maximumTotalNanoseconds.exchange(0, std::memory_order_relaxed);
    return totals;
}

void DebugPerformanceInstrumentation::Start(IPluginSelf* self)
{
    InstrumentationState& state = State();
    Lifecycle lifecycle = state.lifecycle.load(std::memory_order_acquire);
    if (lifecycle == Lifecycle::Dormant)
    {
        if (state.lifecycle.compare_exchange_strong(lifecycle, Lifecycle::Active,
            std::memory_order_acq_rel, std::memory_order_acquire))
        {
            lifecycle = Lifecycle::Active;
        }
        else
        {
            lifecycle = state.lifecycle.load(std::memory_order_acquire);
        }
    }

    if (self != nullptr && lifecycle == Lifecycle::Active)
    {
        IPluginSelf* expectedLogger = nullptr;
        state.loggerSelf.compare_exchange_strong(expectedLogger, self,
            std::memory_order_acq_rel, std::memory_order_acquire);
    }
}

DebugPerformanceInstrumentation::Scope::Scope(EntryPoint entryPoint) noexcept
    : _entryPoint(entryPoint)
{
    InstrumentationState& state = State();
    if (state.lifecycle.load(std::memory_order_acquire) != Lifecycle::Active)
    {
        return;
    }
    state.activeScopes.fetch_add(1, std::memory_order_acq_rel);
    if (state.lifecycle.load(std::memory_order_acquire) != Lifecycle::Active)
    {
        const std::uint64_t remaining = state.activeScopes.fetch_sub(1,
            std::memory_order_acq_rel) - 1;
        if (remaining == 0
            && state.shutdownFlushPending.exchange(false, std::memory_order_acq_rel))
        {
            Flush("plugin shutdown", false, true);
        }
        return;
    }
    _active = true;
    _startedNanoseconds = NowNanoseconds();
}

DebugPerformanceInstrumentation::Scope::~Scope()
{
    if (!_active)
    {
        return;
    }

    const std::uint64_t finishedNanoseconds = NowNanoseconds();
    const std::uint64_t totalNanoseconds = finishedNanoseconds - _startedNanoseconds;
    const std::uint64_t originalNanoseconds = (std::min)(_originalNanoseconds, totalNanoseconds);
    Record(State(), _entryPoint, totalNanoseconds - originalNanoseconds,
        originalNanoseconds, totalNanoseconds);
    _active = false;

    InstrumentationState& state = State();
    if (_shutdown)
    {
        // PluginShutdown can be reentrant inside an already measured callback. Stop admission
        // immediately, then let the final exiting scope publish all samples without waiting here.
        Lifecycle expected = Lifecycle::Active;
        state.lifecycle.compare_exchange_strong(expected, Lifecycle::Closing,
            std::memory_order_acq_rel, std::memory_order_acquire);
        state.shutdownFlushPending.store(true, std::memory_order_release);
        const std::uint64_t remaining = state.activeScopes.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (remaining == 0)
        {
            state.shutdownFlushPending.store(false, std::memory_order_release);
            Flush("plugin shutdown", false, true);
        }
        return;
    }

    if (_boundary != nullptr)
    {
        Flush(_boundary, false, false);
    }
    else if (_entryPoint == EntryPoint::EngineTick)
    {
        Flush(nullptr, true, false);
    }

    const std::uint64_t remaining = state.activeScopes.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (remaining == 0 && state.shutdownFlushPending.exchange(false, std::memory_order_acq_rel))
    {
        // Scopes report before leaving, so no reporter or callback remains when this flush closes leases.
        Flush("plugin shutdown", false, true);
    }
}

DebugPerformanceInstrumentation::Scope::ForwardedCall::ForwardedCall(Scope& parent) noexcept
    : _parent(parent), _startedNanoseconds(parent._active ? NowNanoseconds() : 0),
    _active(parent._active)
{
}

DebugPerformanceInstrumentation::Scope::ForwardedCall::~ForwardedCall()
{
    if (_active)
    {
        _parent._originalNanoseconds += NowNanoseconds() - _startedNanoseconds;
    }
}

DebugPerformanceInstrumentation::Scope::ForwardedCall
DebugPerformanceInstrumentation::Scope::Forwarded() noexcept
{
    return ForwardedCall(*this);
}

void DebugPerformanceInstrumentation::Scope::FlushAfterExit(const char* boundary) noexcept
{
    _boundary = boundary;
}

void DebugPerformanceInstrumentation::Scope::ShutdownAfterExit() noexcept
{
    _shutdown = true;
}
}

#endif
