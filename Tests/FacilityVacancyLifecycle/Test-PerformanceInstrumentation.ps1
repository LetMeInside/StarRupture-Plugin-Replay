param()
$ErrorActionPreference = 'Stop'
$solutionRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$sourceRoot = Join-Path $solutionRoot 'Src'
$header = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Diagnostics\DebugPerformanceInstrumentation.h') -Raw
$implementation = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Diagnostics\DebugPerformanceInstrumentation.cpp') -Raw
$bridge = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Facility\FacilityEventBridge.cpp') -Raw
$plugin = Get-Content -LiteralPath (Join-Path $sourceRoot 'plugin.cpp') -Raw
$config = Get-Content -LiteralPath (Join-Path $sourceRoot 'Config\Config.cpp') -Raw
$network = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Presentation\CompletionPresentationNetwork.cpp') -Raw
$restoration = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Gameplay\PlayerRestorationService.cpp') -Raw
$finale = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1Finale.cpp') -Raw
$completion = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Facility\GameplayCompletionService.cpp') -Raw
$keycard = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Progression\KeycardInterception.cpp') -Raw
$radiation = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Progression\RadiationProtectionService.cpp') -Raw
$presentation = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Presentation\CompletionPresentation.cpp') -Raw
$occupancy = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1VacancyOccupancyProvider.cpp') -Raw
$project = Get-Content -LiteralPath (Join-Path $sourceRoot 'Replay.vcxproj') -Raw

function Assert-PerformanceContract([string]$Source, [string]$Pattern, [string]$Message)
{
    if ($Source -notmatch $Pattern) { throw $Message }
}

Assert-PerformanceContract $header '#ifdef _DEBUG[\s\S]*class DebugPerformanceInstrumentation' 'Measurement types must exist only under _DEBUG.'
Assert-PerformanceContract $header '#define REPLAY_PERF_SCOPE\(entryPoint\)[\s\S]{0,500}#else[\s\S]{0,220}#define REPLAY_PERF_SCOPE\(entryPoint\)' 'Release scope macros must compile to no instrumentation.'
Assert-PerformanceContract $header '#define REPLAY_PERF_FORWARD\(scope, expression\)[\s\S]{0,500}#else[\s\S]{0,220}#define REPLAY_PERF_FORWARD\(scope, expression\) do \{ expression; \} while \(false\)' 'Release forwarding must preserve the original call without measurement.'
Assert-PerformanceContract $implementation '#ifdef _DEBUG[\s\S]*std::chrono::steady_clock[\s\S]*#endif' 'All timing implementation must be excluded from Release.'
Assert-PerformanceContract $implementation 'ReportIntervalNanoseconds = 5''000''000''000ULL' 'Periodic reports must use the five second monotonic interval.'
Assert-PerformanceContract $implementation 'maximumReplayNanoseconds[\s\S]{0,160}maximumOriginalNanoseconds[\s\S]{0,120}maximumTotalNanoseconds' 'Each entry point must aggregate maximum duration.'
Assert-PerformanceContract $implementation 'IPluginSelf\* self = AcquireLogger\(state\);[\s\S]{0,350}if \(self == nullptr\)[\s\S]{0,220}return;[\s\S]{0,260}std::unique_lock<std::mutex> reportLock' 'Measurements must remain buffered when no logger is attached.'
Assert-PerformanceContract $implementation 'reportLock\.unlock\(\);[\s\S]{0,350}WriteReport\(self' 'The reporting mutex must be released before writing logs.'
Assert-PerformanceContract $implementation 'Record\(State\(\), _entryPoint[\s\S]{0,2200}Flush\(_boundary' 'Lifecycle reports must record their own callback before flushing.'
Assert-PerformanceContract $implementation 'Lifecycle::Closing[\s\S]{0,700}shutdownFlushPending[\s\S]{0,600}Flush\("plugin shutdown"' 'Shutdown must defer final reporting until nested and concurrent scopes have exited.'
Assert-PerformanceContract $implementation 'ReporterClosedBit[\s\S]{0,800}RetireIfQuiescent' 'Logger retirement must close new leases and defer release until active reporters finish.'
if ($implementation -match 'while\s*\([^)]*(?:activeScopes|activeReporters)')
{
    throw 'Shutdown must not spin while waiting for callbacks or reporters that may depend on the waiting thread.'
}
Assert-PerformanceContract $plugin 'DebugPerformanceInstrumentation::Start\(self\)[\s\S]{0,150}PluginLoadHooks' 'Loader hook resolution must start and measure its external entry point.'
Assert-PerformanceContract $plugin 'GetPluginInfo\(\)[\s\S]{0,220}Start\(nullptr\)[\s\S]{0,180}EntryPoint::GetPluginInfo' 'The exported metadata getter must be measured before loader hooks provide a logger.'
Assert-PerformanceContract $plugin 'GetPluginWireInfo\(\)[\s\S]{0,220}Start\(nullptr\)[\s\S]{0,180}EntryPoint::GetPluginWireInfo' 'The exported wire metadata getter must be measured before loader hooks provide a logger.'
Assert-PerformanceContract $plugin 'PluginInit\);[\s\S]{0,150}REPLAY_PERF_FLUSH_AFTER_EXIT\("plugin initialization"\)' 'Plugin initialization must flush its own complete timing sample.'
Assert-PerformanceContract $plugin 'PluginShutdown\);[\s\S]{0,150}REPLAY_PERF_SHUTDOWN_AFTER_EXIT\(\)' 'Plugin shutdown must flush its complete timing sample.'
foreach ($entry in @('WorldBeginPlay','WorldEndPlay','SaveLoaded','ExperienceLoadComplete','EngineTick','ActorBeginPlay'))
{
    Assert-PerformanceContract $bridge "EntryPoint::$entry" "Facility callback $entry must be measured."
}
Assert-PerformanceContract $bridge 'BoundedObservationCalls[\s\S]{0,400}PlayerRestorationService::ObservePendingDebug' 'The existing bounded observation timing must remain active.'
Assert-PerformanceContract $bridge 'HandleActorBeginPlay\(void\* actor\)[\s\S]{0,180}EntryPoint::ActorBeginPlay' 'Actor callback timing must use the shared entry point facility.'
Assert-PerformanceContract $config 'OnConfigChanged\([\s\S]{0,140}EntryPoint::ConfigChanged' 'Configuration callbacks must be measured.'
foreach ($entry in @('PlayerJoined','PlayerLeft'))
{
    Assert-PerformanceContract $occupancy "EntryPoint::$entry" "Player callback $entry must be measured."
}
foreach ($entry in @('NetworkClientReady','NetworkServerReady','NetworkMessageReceived','RenderRegenerationNotice'))
{
    Assert-PerformanceContract $network "EntryPoint::$entry" "Network or UI callback $entry must be measured."
}

$detours = @(
    @{ Source = $restoration; Name = 'LoadPlayerCharacterDataDetour' },
    @{ Source = $restoration; Name = 'GetCharacterPlayerSaveDataDetour' },
    @{ Source = $restoration; Name = 'PreLoginAsyncDetour' },
    @{ Source = $restoration; Name = 'NetConnectionCleanUpDetour' },
    @{ Source = $finale; Name = 'TimelineEventOnPlayDetour' },
    @{ Source = $finale; Name = 'TimelineEventOnCompletedDetour' },
    @{ Source = $completion; Name = 'OnCompletedDetour' },
    @{ Source = $completion; Name = 'FlowExecuteDetour' },
    @{ Source = $completion; Name = 'FlowDeactivateDetour' },
    @{ Source = $completion; Name = 'WaitFlowEventExecuteDetour' },
    @{ Source = $keycard; Name = 'HasRequiredCardDetour' },
    @{ Source = $radiation; Name = 'SetRadiationLevelDetour' },
    @{ Source = $presentation; Name = 'PopupExecuteDetour' },
    @{ Source = $presentation; Name = 'ShowInfoPopupWindowDetour' }
)
foreach ($detour in $detours)
{
    Assert-PerformanceContract $detour.Source "EntryPoint::$($detour.Name)" "$($detour.Name) must be measured from entry."
}
$detourSources = @($restoration, $finale, $completion, $keycard, $radiation, $presentation) | Select-Object -Unique
foreach ($source in $detourSources)
{
    $originalCallCount = [regex]::Matches($source, '_original[A-Za-z0-9_]*\(').Count
    $forwardedCallCount = [regex]::Matches($source,
        'REPLAY_PERF_FORWARD\(\s*replayPerformanceScope\s*,\s*(?:[A-Za-z_][A-Za-z0-9_]*\s*=\s*)?_original[A-Za-z0-9_]*\(').Count
    if ($originalCallCount -ne $forwardedCallCount)
    {
        throw "Native trampoline measurement mismatch: original calls = $originalCallCount, measured calls = $forwardedCallCount."
    }
}
if ([regex]::Matches($completion, 'REPLAY_PERF_FORWARD\(replayPerformanceScope, _originalFlowExecute').Count -ne 2)
{
    throw 'Both conditional FlowExecute trampoline paths must be timed.'
}
if ([regex]::Matches($presentation, 'REPLAY_PERF_FORWARD\(replayPerformanceScope').Count -lt 7)
{
    throw 'Every conditional popup trampoline path must be timed.'
}
Assert-PerformanceContract $project 'DebugPerformanceInstrumentation\.cpp" Condition="[^\"]*Debug[^\"]*' 'The measurement implementation must be excluded from Release configurations.'

Write-Output 'Debug entry point instrumentation source contracts passed.'
