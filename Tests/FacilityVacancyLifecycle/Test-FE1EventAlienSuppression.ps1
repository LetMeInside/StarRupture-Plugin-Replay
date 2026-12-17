param()

$ErrorActionPreference = 'Stop'

$repositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path

function Read-ReplaySource([string] $relativePath)
{
    return Get-Content -LiteralPath (Join-Path $repositoryRoot $relativePath) -Raw
}

function Assert-ReplaySourceMatch([string] $source, [string] $pattern, [string] $message)
{
    if ($source -notmatch $pattern)
    {
        throw $message
    }
}

function Assert-ReplaySourceAbsent([string] $source, [string] $pattern, [string] $message)
{
    if ($source -match $pattern)
    {
        throw $message
    }
}

$configHeader = Read-ReplaySource 'Src\Config\Config.h'
$configSource = Read-ReplaySource 'Src\Config\Config.cpp'
$finaleHeader = Read-ReplaySource 'Src\Facilities\FE1\FE1Finale.h'
$finaleSource = Read-ReplaySource 'Src\Facilities\FE1\FE1Finale.cpp'
$nativeHeader = Read-ReplaySource 'Src\Native\NativeApi.h'
$nativeSource = Read-ReplaySource 'Src\Native\NativeApi.cpp'
$fingerprintsHeader = Read-ReplaySource 'Src\Native\Fingerprints.h'
$fingerprintsSource = Read-ReplaySource 'Src\Native\Fingerprints.cpp'
$pluginSource = Read-ReplaySource 'Src\plugin.cpp'

Assert-ReplaySourceMatch $configSource '#ifdef _DEBUG[\s\S]{0,700}"DisableEventAliens"[\s\S]{0,180}"false"' `
    'DisableEventAliens must be registered with a disabled default in Debug builds.'
Assert-ReplaySourceMatch $configSource '#ifdef _DEBUG[\s\S]{0,1200}bool ReplayConfig::ReadDisableEventAliens[\s\S]{0,350}ReadBool\(self, "Debug", "DisableEventAliens", false\)' `
    'DisableEventAliens must be read only through its Debug configuration accessor.'
Assert-ReplaySourceMatch $configHeader '#ifdef _DEBUG[\s\S]{0,1200}ReadDisableEventAliens' `
    'The Debug configuration accessor must be excluded from Release declarations.'
Assert-ReplaySourceMatch $finaleHeader '#ifdef _DEBUG[\s\S]{0,1400}InitializeEventAlienSuppression[\s\S]{0,2000}TimelineEventOnPlayDetour' `
    'Finale suppression declarations must be excluded from Release builds.'
Assert-ReplaySourceMatch $finaleSource '#ifdef _DEBUG[\s\S]{0,12000}TimelineEventOnPlayDetour' `
    'Finale suppression implementation must be excluded from Release builds.'
Assert-ReplaySourceMatch $finaleSource '#ifdef _DEBUG\s+#include <string>\s+#endif' `
    'Suppression only standard library dependencies must be Debug only.'
Assert-ReplaySourceMatch $finaleSource 'IsFinaleWaveEvent[\s\S]{0,300}"BP_MainEngine_Event_WavE_1_C"' `
    'Suppression must match only the authored FE1 finale wave actor class.'
Assert-ReplaySourceMatch $finaleSource 'timelineEvent->GetLevel\(\)[\s\S]{0,180}Mapped\.LevelOwningWorld\.In\(actorLevel\)' `
    'Suppression must resolve the timeline actor world through its owning level and the existing mapped field.'
Assert-ReplaySourceAbsent $finaleSource 'timelineEvent->GetWorld\(' `
    'Suppression must not use an unsupported timeline actor GetWorld member.'
Assert-ReplaySourceMatch $finaleSource 'AllowsGameplayMutation\(world\)' `
    'Suppression must be admitted only for runtime authoritative gameplay.'
Assert-ReplaySourceMatch $finaleSource 'const bool originalRequirement = completionRequirement != nullptr[\s\S]{0,100}\*completionRequirement;[\s\S]{0,650}originalRequirement' `
    'Suppression must preserve the property value captured before the native event starts.'
Assert-ReplaySourceMatch $finaleSource '\*completionRequirement = false;[\s\S]{0,180}REPLAY_PERF_FORWARD\(replayPerformanceScope, _originalTimelineEventOnPlay\(timelineEvent\)\);[\s\S]{0,120}\*completionRequirement = originalRequirement;' `
    'The native combat requirement must be cleared before native OnPlay selects the timeline state.'
Assert-ReplaySourceMatch $finaleSource 'state == SDK::ECrTimelineState::Playing[\s\S]{0,100}&& originalRequirement' `
    'Completion admission must only temporarily change the originally true requirement on a Playing wave.'
Assert-ReplaySourceAbsent $finaleSource 'TimelineEventOnCompletedDetour\([\s\S]{0,1500}ReadDisableEventAliens' `
    'A configuration change during an active wave must not revoke its already selected native progression.'
Assert-ReplaySourceMatch $finaleSource '\*completionRequirement = false;[\s\S]{0,180}REPLAY_PERF_FORWARD\(replayPerformanceScope, _originalTimelineEventOnCompleted\(timelineEvent\)\);[\s\S]{0,150}\*completionRequirement = originalRequirement;' `
    'The native completion callback must see the cleared property, after which Replay restores the captured value.'
Assert-ReplaySourceAbsent $finaleSource 'std::vector<.*Timeline|TWeakObjectPtr<.*ACrTimelineEvent|pending.*TimelineEvent' `
    'Suppression must not retain actors in a separate event state manager.'
Assert-ReplaySourceMatch $nativeHeader '#ifdef _DEBUG[\s\S]{0,800}TimelineEventCallback' `
    'Native timeline callback bindings must be Debug only.'
Assert-ReplaySourceMatch $nativeSource '#ifdef _DEBUG[\s\S]{0,500}TimelineEventOnPlay = reinterpret_cast[\s\S]{0,250}TimelineEventOnCompleted = reinterpret_cast' `
    'Native timeline function bindings must be Debug only.'
Assert-ReplaySourceMatch $fingerprintsHeader '#ifdef _DEBUG[\s\S]{0,500}TimelineAllEnemiesMustBeDead' `
    'The mapped native property must be Debug only.'
Assert-ReplaySourceMatch $fingerprintsSource '#ifdef _DEBUG[\s\S]{0,1000}bAllEnemiesShouldBeDeadToComplete' `
    'The native property mapping must be Debug only.'
Assert-ReplaySourceMatch $fingerprintsSource '#ifdef _DEBUG[\s\S]{0,400}TimelineEventOnPlayPattern[\s\S]{0,300}TimelineEventOnCompletedPattern' `
    'Native timeline fingerprints must be Debug only.'
Assert-ReplaySourceMatch $fingerprintsSource 'addresses\.TimelineEventOnPlay,[\s\S]{0,180}"ACrTimelineEvent::OnPlay", TimelineEventOnPlayPattern, PLUGIN_SCAN_CODE' `
    'The leaf OnPlay thunk must use executable code address validation.'
Assert-ReplaySourceMatch $fingerprintsSource 'addresses\.TimelineEventOnCompleted,[\s\S]{0,180}"ACrTimelineEvent::OnCompleted", TimelineEventOnCompletedPattern\);' `
    'OnCompleted must retain the default function start address validation.'
Assert-ReplaySourceMatch $fingerprintsSource 'TimelineEventOnCompletedPattern\[\][\s\S]{0,180}"40 53 48 83 EC 20 80 B9 76 03 00 00 00' `
    'The OnCompleted fallback must include the leading REX prefix at both native entries.'
Assert-ReplaySourceMatch $fingerprintsSource 'ActiveAiCountPattern\[\][\s\S]{0,500}41 B9 A9 00 00' `
    'The AI count pattern must begin at the native method entry.'
Assert-ReplaySourceMatch $fingerprintsSource 'UMassEnemyAiHandlerSubsystem::GetActiveAiCount"[\s\S]{0,180}ActiveAiCountPattern' `
    'The AI count binding and its CL-131596 fallback must both resolve the native function entry.'
Assert-ReplaySourceMatch $fingerprintsSource '"UWorld::GetSubsystem<UAuItemDataBaseSubsystem>", ItemDataBaseSubsystemLocator,[\s\S]{0,100}PLUGIN_SCAN_FUNCTION_START, 0' `
    'The item database subsystem binding must follow its locator call to the native function entry.'
Assert-ReplaySourceMatch $fingerprintsSource 'address, key, pattern, PLUGIN_SCAN_FUNCTION_START' `
    'The general native binding default must remain function start validation.'
Assert-ReplaySourceMatch $pluginSource '#ifdef _DEBUG[\s\S]{0,500}InitializeEventAlienSuppression' `
    'Debug suppression hooks must only initialize from Debug builds.'
Assert-ReplaySourceMatch $pluginSource '#ifdef _DEBUG[\s\S]{0,500}ShutdownEventAlienSuppression' `
    'Debug suppression hooks must only shut down from Debug builds.'
Assert-ReplaySourceMatch $finaleSource 'TimelineEventOnCompletedDetour[\s\S]{0,1600}_originalTimelineEventOnCompleted\(timelineEvent\)' `
    'Native wave completion must remain genuine and must not be synthesized.'
Assert-ReplaySourceMatch $configSource 'Suppress Forgotten Engine finale wave enemies while retaining native wave timelines' `
    'The configuration description must explain its native timeline behavior.'

$combinedSource = @(
    $configHeader,
    $configSource,
    $finaleHeader,
    $finaleSource,
    $nativeHeader,
    $nativeSource,
    $fingerprintsHeader,
    $fingerprintsSource,
    $pluginSource
) -join ''
if ($combinedSource -match 'bSkipFightSequence')
{
    throw 'The unsuitable authored skip dispatch must not be used by the suppression implementation.'
}

$solutionFile = Get-ChildItem -LiteralPath $repositoryRoot -Filter '*.sln' | Select-Object -First 1
if ($null -eq $solutionFile)
{
    throw 'Replay solution file was not found.'
}

$solution = Get-Content -LiteralPath $solutionFile.FullName -Raw
$expectedConfigurations = @(
    'Debug|x64',
    'Release|x64',
    'Client Debug|x64',
    'Client Release|x64',
    'Server Debug|x64',
    'Server Release|x64',
    'Client Debug Experimental|x64',
    'Server Debug Experimental|x64'
)
foreach ($configuration in $expectedConfigurations)
{
    $escaped = [regex]::Escape($configuration)
    if ($solution -notmatch "(?m)^\s*$escaped\s*=")
    {
        throw "Replay solution is missing configuration $configuration."
    }
}

Write-Output 'FE1 native event alien suppression source contracts passed.'
