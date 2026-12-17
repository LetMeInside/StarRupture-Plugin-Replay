#include "Services/Diagnostics/DebugPerformanceInstrumentation.h"
#include "plugin_interface.h"

#include <array>
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using Replay::DebugPerformanceInstrumentation;

namespace
{
std::mutex g_logMutex;
std::vector<std::string> g_logLines;
std::atomic<bool> g_shutdownFromLogger{false};

bool Check(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << message << '\n';
        return false;
    }
    return true;
}

void CaptureInfo(const IPluginSelf*, const char* format, ...)
{
    char line[2048]{};
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    std::lock_guard<std::mutex> lock(g_logMutex);
    g_logLines.emplace_back(line);
    if (g_shutdownFromLogger.exchange(false, std::memory_order_acq_rel))
    {
        DebugPerformanceInstrumentation::Scope shutdown(
            DebugPerformanceInstrumentation::EntryPoint::PluginShutdown);
        shutdown.ShutdownAfterExit();
    }
}

bool ReturnThroughNestedNativeMeasurement()
{
    DebugPerformanceInstrumentation::Scope outer(
        DebugPerformanceInstrumentation::EntryPoint::OnCompletedDetour);
    {
        auto forwarded = outer.Forwarded();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    {
        auto forwarded = outer.Forwarded();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    {
        DebugPerformanceInstrumentation::Scope nested(
            DebugPerformanceInstrumentation::EntryPoint::FlowExecuteDetour);
    }
    outer.FlushAfterExit("test lifecycle");
    return false;
}

bool TestIntervalTotalsAndReset()
{
    DebugPerformanceInstrumentation::Aggregate aggregate;
    aggregate.Add(100, 50, 150);
    aggregate.Add(200, 20, 220);
    const auto totals = aggregate.Drain();
    if (!Check(totals.calls == 2, "Aggregate must count every invocation.")) return false;
    if (!Check(totals.replayNanoseconds == 300, "Aggregate must total Replay time.")) return false;
    if (!Check(totals.originalNanoseconds == 70, "Aggregate must total forwarded native time.")) return false;
    if (!Check(totals.totalNanoseconds == 370, "Aggregate must total inclusive time.")) return false;
    if (!Check(totals.maximumReplayNanoseconds == 200, "Aggregate must retain maximum Replay time.")) return false;
    if (!Check(totals.maximumOriginalNanoseconds == 50, "Aggregate must retain maximum forwarded time.")) return false;
    if (!Check(totals.maximumTotalNanoseconds == 220, "Aggregate must retain maximum total time.")) return false;

    const auto empty = aggregate.Drain();
    if (!Check(empty.calls == 0 && empty.totalNanoseconds == 0,
        "Draining must reset the interval.")) return false;
    aggregate.Add(7, 3, 10);
    const auto nextInterval = aggregate.Drain();
    return Check(nextInterval.calls == 1 && nextInterval.totalNanoseconds == 10,
        "A drained aggregate must accept the next interval.");
}

bool TestContinuedMeasurement()
{
    DebugPerformanceInstrumentation::Aggregate aggregate;
    constexpr std::uint64_t repetitions = 250'000;
    for (std::uint64_t index = 0; index < repetitions; ++index)
    {
        aggregate.Add(2, 3, 5);
    }

    const auto totals = aggregate.Drain();
    return Check(totals.calls == repetitions
        && totals.replayNanoseconds == repetitions * 2
        && totals.originalNanoseconds == repetitions * 3
        && totals.totalNanoseconds == repetitions * 5,
        "Measurement aggregation must continue without an invocation cap.");
}

bool TestConcurrentMeasurement()
{
    DebugPerformanceInstrumentation::Aggregate aggregate;
    constexpr std::size_t threadCount = 8;
    constexpr std::uint64_t repetitionsPerThread = 20'000;
    std::array<std::thread, threadCount> workers{};
    for (auto& worker : workers)
    {
        worker = std::thread([&aggregate]()
        {
            for (std::uint64_t index = 0; index < repetitionsPerThread; ++index)
            {
                aggregate.Add(2, 3, 5);
            }
        });
    }
    for (auto& worker : workers)
    {
        worker.join();
    }

    const auto totals = aggregate.Drain();
    constexpr std::uint64_t expectedCalls = threadCount * repetitionsPerThread;
    return Check(totals.calls == expectedCalls
        && totals.replayNanoseconds == expectedCalls * 2
        && totals.originalNanoseconds == expectedCalls * 3
        && totals.totalNanoseconds == expectedCalls * 5,
        "Concurrent entry point samples must aggregate without loss.");
}

bool TestShutdownFlush(IPluginSelf* self);

bool TestEarlyReturnAndNestedForwarding()
{
    IPluginLogger logger{};
    logger.Info = CaptureInfo;
    IPluginSelf self{};
    self.name = "Replay";
    self.logger = &logger;

    DebugPerformanceInstrumentation::Start(nullptr);
    {
        DebugPerformanceInstrumentation::Scope metadata(
            DebugPerformanceInstrumentation::EntryPoint::GetPluginInfo);
    }
    {
        DebugPerformanceInstrumentation::Scope metadata(
            DebugPerformanceInstrumentation::EntryPoint::GetPluginWireInfo);
    }
    {
        DebugPerformanceInstrumentation::Scope preInitializationBoundary(
            DebugPerformanceInstrumentation::EntryPoint::WorldEndPlay);
        preInitializationBoundary.FlushAfterExit("pre initialization probe");
    }

    // PluginInit attaches the logger and publishes metadata calls made before initialization.
    DebugPerformanceInstrumentation::Start(&self);
    {
        DebugPerformanceInstrumentation::Scope initialization(
            DebugPerformanceInstrumentation::EntryPoint::PluginInit);
        initialization.FlushAfterExit("plugin initialization");
    }

    bool earlyMetadataReported = false;
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        const bool pluginInfo = std::any_of(g_logLines.begin(), g_logLines.end(),
            [](const std::string& line)
            {
                return line.find("function = GetPluginInfo") != std::string::npos
                    && line.find("calls = 1") != std::string::npos;
            });
        const bool wireInfo = std::any_of(g_logLines.begin(), g_logLines.end(),
            [](const std::string& line)
            {
                return line.find("function = GetPluginWireInfo") != std::string::npos
                    && line.find("calls = 1") != std::string::npos;
            });
        const bool preInitializationSample = std::any_of(g_logLines.begin(), g_logLines.end(),
            [](const std::string& line)
            {
                return line.find("function = FacilityEventBridge::HandleWorldEndPlay")
                        != std::string::npos
                    && line.find("boundary = plugin initialization") != std::string::npos;
            });
        earlyMetadataReported = pluginInfo && wireInfo && preInitializationSample;
    }
    if (!Check(earlyMetadataReported,
        "Plugin initialization must publish metadata measurements collected before it.")) return false;

    const bool result = ReturnThroughNestedNativeMeasurement();
    if (!Check(!result, "Early-return fixture must take its early return.")) return false;

    bool outerFound = false;
    bool nestedFound = false;
    bool outerCountAndBoundary = false;
    bool originalTimePositive = false;
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        const auto outer = std::find_if(g_logLines.begin(), g_logLines.end(),
            [](const std::string& line)
            {
                return line.find("function = GameplayCompletionService::OnCompletedDetour")
                    != std::string::npos;
            });
        const auto nested = std::find_if(g_logLines.begin(), g_logLines.end(),
            [](const std::string& line)
            {
                return line.find("function = GameplayCompletionService::FlowExecuteDetour")
                    != std::string::npos;
            });
        outerFound = outer != g_logLines.end();
        nestedFound = nested != g_logLines.end();
        if (outerFound)
        {
            outerCountAndBoundary = outer->find("calls = 1") != std::string::npos
                && outer->find("boundary = test lifecycle") != std::string::npos;
            const auto originalTime = outer->find("originalTotalMs = ");
            originalTimePositive = originalTime != std::string::npos
                && std::stod(outer->substr(originalTime + 17)) > 0.0;
        }
    }
    if (!Check(outerFound && nestedFound,
        "Early-return and nested scopes must both be reported.")) return false;
    if (!Check(outerCountAndBoundary,
        "Lifecycle flush must include the outer callback's completed sample.")) return false;
    if (!Check(originalTimePositive,
        "Both forwarded native calls must contribute to original execution time.")) return false;

    // Keep these samples pending until the periodic report so a detached logger cannot be
    // hidden by another lifecycle flush.
    DebugPerformanceInstrumentation::Start(nullptr);
    {
        DebugPerformanceInstrumentation::Scope metadata(
            DebugPerformanceInstrumentation::EntryPoint::GetPluginInfo);
    }
    {
        DebugPerformanceInstrumentation::Scope metadata(
            DebugPerformanceInstrumentation::EntryPoint::GetPluginWireInfo);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5100));
    {
        DebugPerformanceInstrumentation::Scope tick(
            DebugPerformanceInstrumentation::EntryPoint::EngineTick);
    }
    bool periodicReportFound = false;
    bool postInitializationMetadataReported = false;
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        periodicReportFound = std::any_of(g_logLines.begin(), g_logLines.end(),
            [](const std::string& line)
            {
                return line.find("function = FacilityEventBridge::HandleEngineTick")
                        != std::string::npos
                    && line.find("intervalSeconds = 5.") != std::string::npos
                    && line.find("calls = 1") != std::string::npos;
            });
        const auto pluginInfoReports = std::count_if(g_logLines.begin(), g_logLines.end(),
            [](const std::string& line)
            {
                return line.find("function = GetPluginInfo") != std::string::npos;
            });
        const auto wireInfoReports = std::count_if(g_logLines.begin(), g_logLines.end(),
            [](const std::string& line)
            {
                return line.find("function = GetPluginWireInfo") != std::string::npos;
            });
        postInitializationMetadataReported = pluginInfoReports >= 2 && wireInfoReports >= 2;
    }
    if (!Check(periodicReportFound,
        "Engine ticks must publish measurements after the five second interval.")) return false;
    if (!Check(postInitializationMetadataReported,
        "Metadata queries after initialization must remain measurable and report periodically.")) return false;
    return TestShutdownFlush(&self);
}

bool TestShutdownFlush(IPluginSelf* self)
{
    std::atomic<bool> workerEntered{false};
    std::atomic<bool> releaseWorker{false};
    std::thread worker([&workerEntered, &releaseWorker]()
    {
        DebugPerformanceInstrumentation::Scope networkCallback(
            DebugPerformanceInstrumentation::EntryPoint::NetworkMessageReceived);
        workerEntered.store(true, std::memory_order_release);
        while (!releaseWorker.load(std::memory_order_acquire))
        {
            std::this_thread::yield();
        }
    });
    while (!workerEntered.load(std::memory_order_acquire))
    {
        std::this_thread::yield();
    }

    g_shutdownFromLogger.store(true, std::memory_order_release);
    {
        DebugPerformanceInstrumentation::Scope enclosingCallback(
            DebugPerformanceInstrumentation::EntryPoint::ActorBeginPlay);
        enclosingCallback.FlushAfterExit("reentrant logger test");
    }
    releaseWorker.store(true, std::memory_order_release);
    worker.join();

    bool shutdownReported = false;
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        const bool shutdown = std::any_of(g_logLines.begin(), g_logLines.end(),
            [](const std::string& line)
            {
                return line.find("function = PluginShutdown") != std::string::npos
                    && line.find("boundary = plugin shutdown") != std::string::npos;
            });
        const bool enclosing = std::any_of(g_logLines.begin(), g_logLines.end(),
            [](const std::string& line)
            {
                return line.find("function = FacilityEventBridge::HandleActorBeginPlay")
                        != std::string::npos
                    && line.find("boundary = reentrant logger test") != std::string::npos;
            });
        const bool concurrent = std::any_of(g_logLines.begin(), g_logLines.end(),
            [](const std::string& line)
            {
                return line.find("function = CompletionPresentationNetwork::OnServerMessage")
                        != std::string::npos
                    && line.find("boundary = plugin shutdown") != std::string::npos;
            });
        shutdownReported = shutdown && enclosing && concurrent;
    }
    if (!Check(shutdownReported,
        "Shutdown must defer safely for enclosing and concurrent scopes, then flush them.")) return false;

    std::size_t logCountBeforeRetiredProbe = 0;
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        logCountBeforeRetiredProbe = g_logLines.size();
    }
    DebugPerformanceInstrumentation::Start(nullptr);
    DebugPerformanceInstrumentation::Start(self);
    {
        DebugPerformanceInstrumentation::Scope metadata(
            DebugPerformanceInstrumentation::EntryPoint::GetPluginInfo);
        metadata.FlushAfterExit("post shutdown probe");
    }
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        const bool reopened = g_logLines.size() != logCountBeforeRetiredProbe
            || std::any_of(g_logLines.begin(), g_logLines.end(),
                [](const std::string& line)
                {
                    return line.find("boundary = post shutdown probe") != std::string::npos;
                });
        return Check(!reopened,
            "Metadata queries after shutdown must not reopen reporting.");
    }
}
}

int main()
{
    return TestIntervalTotalsAndReset()
        && TestContinuedMeasurement()
        && TestConcurrentMeasurement()
        && TestEarlyReturnAndNestedForwarding() ? 0 : 1;
}
