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

$diagnosticsHeader = Read-ReplaySource 'Src\Facilities\FE1\FE1Diagnostics.h'
$diagnosticsSource = Read-ReplaySource 'Src\Facilities\FE1\FE1Diagnostics.cpp'
$progressionSource = Read-ReplaySource 'Src\Facilities\FE1\FE1Progression.cpp'
$eventBridgeSource = Read-ReplaySource 'Src\Services\Facility\FacilityEventBridge.cpp'
Assert-ReplaySourceMatch $diagnosticsSource 'void FE1Diagnostics::ObserveEffectiveEnemySettings[\s\S]{0,700}GetCustomGameSettings\(\)' `
    'Restored native enemy settings must be observed in Debug.'
Assert-ReplaySourceMatch $eventBridgeSource '#ifdef _DEBUG\s+FE1Diagnostics::ObserveEffectiveEnemySettings\(world, "experience load complete"\)' `
    'Effective settings must be captured after native experience and save restoration.'
Assert-ReplaySourceMatch $diagnosticsSource 'Debug ordinary Mass spawner lifecycle observation initialized' `
    'Mass spawner observations must use the existing automatic Debug lifecycle.'
Assert-ReplaySourceAbsent $diagnosticsSource 'RegisterOnAfterActivate|RegisterOnBeforeActivate|AfterSpawnerActivation' `
    'Ordinary spawner diagnostics must not rely on the actor activation callback that the Mass StateTree bypasses.'
Assert-ReplaySourceMatch $diagnosticsSource 'MaximumSpawnerSnapshotsPerObservation = 4' `
    'Periodic observation must define a small maximum number of full per-spawner snapshots.'
Assert-ReplaySourceMatch $diagnosticsSource 'const std::size_t observationCount = std::min\(' `
    'Periodic observation must apply the maximum to the actual sampled-spawner count.'
Assert-ReplaySourceMatch $diagnosticsSource 'ObserveOrdinarySpawner\(actor, "round-robin sample", false\)' `
    'Periodic observation must cap full per-spawner snapshots and distribute them across retained actor identities.'
Assert-ReplaySourceMatch $diagnosticsSource 'FoundableWeakValid\(&observation.ActorIdentity\)[\s\S]{0,1800}g_ordinarySpawnerObservations\.erase\(observationIterator\)' `
    'Periodic observations must reacquire actors through validated weak identities and retire stale entries.'
Assert-ReplaySourceMatch $diagnosticsSource 'if \(spawnedCount > 0 \|\| activeAi > 0\)[\s\S]{0,180}g_ordinarySpawnerObservations\.erase\(observationIterator\)' `
    'Resolved observations must still retire immediately when authoritative enemy creation is observed.'
Assert-ReplaySourceMatch $diagnosticsSource 'SecondsSinceLastReport >= 5\.0' `
    'Unchanged GUID-correlated observations must retain their five second report interval.'
Assert-ReplaySourceMatch $diagnosticsSource 'ResolveSpawnerTriggerClassIdentities\(\);[\s\S]{0,1200}observationKeys' `
    'Reusable trigger class identities must be resolved outside the per-spawner observation loop.'
Assert-ReplaySourceAbsent $diagnosticsSource 'FindObjectFast|CrStateTreeFragment|stateTree = ' `
    'The hot diagnostic path must not scan the global UObject array for an un-interpreted StateTree byte dump.'
Assert-ReplaySourceMatch $diagnosticsSource 'const bool capturedThisSample = !observation\.TriggerComponentsCaptured;[\s\S]{0,800}if \(capturedThisSample\)[\s\S]{0,500}queryComponents\(false\)' `
    'Trigger components must be enumerated through the retained actor observation cache.'
if ([regex]::Matches($diagnosticsSource, 'K2_GetComponentsByClass').Count -ne 1)
{
    throw 'Actor-local component lookup must have one bounded call site shared by component class.'
}
Assert-ReplaySourceMatch $diagnosticsSource 'SpawnerTriggerComponentObservation[\s\S]{0,300}FWeakObjectPtr Identity[\s\S]{0,180}UActorComponent\* Address[\s\S]{0,180}bool HasWeakIdentity' `
    'Component observations must retain weak identity when available and a guarded actor-local fallback address.'
Assert-ReplaySourceMatch $diagnosticsSource 'g_spawnerTriggerClassResolution = SpawnerTriggerClassResolution::Failed;[\s\S]{0,1800}UMassEnemySpawnerTriggerBox::StaticClass\(\)' `
    'A failed trigger class lookup must be latched before SDK StaticClass can retry its global scan.'
if ([regex]::Matches($diagnosticsSource, 'UMassEnemySpawnerTrigger(Box|Sphere)::StaticClass\(\)').Count -ne 2)
{
    throw 'The two cached SDK trigger class providers must each be called once in Replay source.'
}
$cacheClearStart = $diagnosticsSource.IndexOf('void FE1Diagnostics::ClearClassClassificationCache()')
$cacheClearEnd = $diagnosticsSource.IndexOf('#endif', $cacheClearStart)
if ($cacheClearStart -lt 0 -or $cacheClearEnd -lt 0)
{
    throw 'The diagnostic class-cache lifecycle boundary could not be inspected.'
}
$cacheClearBody = $diagnosticsSource.Substring($cacheClearStart, $cacheClearEnd - $cacheClearStart)
Assert-ReplaySourceAbsent $cacheClearBody 'g_spawnerTriggerClassResolution|g_spawnerTriggerBoxClass|g_spawnerTriggerSphereClass' `
    'World cache clears must not reset a failed SDK lookup and permit another global scan during gameplay.'
Assert-ReplaySourceMatch $diagnosticsSource 'UMassEnemySpawnerTriggerBox::StaticClass\(\)[\s\S]{0,260}UMassEnemySpawnerTriggerSphere::StaticClass\(\)[\s\S]{0,300}g_spawnerTriggerBoxClass = boxClass[\s\S]{0,180}g_spawnerTriggerSphereClass = sphereClass[\s\S]{0,180}SpawnerTriggerClassResolution::Available' `
    'Native trigger classes must use cached SDK pointers without weak-serial capture.'
Assert-ReplaySourceMatch $diagnosticsSource 'bool& queried = isSphere \? sphereComponentsQueried : boxComponentsQueried;[\s\S]{0,100}if \(queried\)[\s\S]{0,70}return true;[\s\S]{0,70}queried = true;[\s\S]{0,400}K2_GetComponentsByClass' `
    'Fallback membership must query each component class at most once per sampled actor.'
Assert-ReplaySourceMatch $diagnosticsSource 'std::vector<SpawnerTriggerComponentObservation> stagedComponents[\s\S]{0,1700}observation\.TriggerComponents = std::move\(stagedComponents\)[\s\S]{0,140}observation\.TriggerComponentsCaptured = true' `
    'Per-actor trigger components must be staged and committed only after complete actor-local discovery.'
Assert-ReplaySourceMatch $diagnosticsSource 'TryCaptureWeakIdentity\([\s\S]{0,80}component, &identity\)[\s\S]{0,300}hasWeakIdentity, isSphere' `
    'Components without weak serial identities must be retained for guarded membership validation.'
Assert-ReplaySourceMatch $diagnosticsSource 'liveComponents\.begin\(\), liveComponents\.end\(\),[\s\S]{0,180}component\.Address[\s\S]{0,220}component\.Name' `
    'Fallback components must be confirmed in the current actor-local collection before dereference.'
Assert-ReplaySourceMatch $diagnosticsSource 'cached trigger component is missing or replaced in its actor[\s\S]{0,300}TriggerComponents\.clear\(\)[\s\S]{0,120}TriggerComponentsCaptured = false' `
    'Missing or replaced fallback components must invalidate the cached actor observation.'
Assert-ReplaySourceMatch $diagnosticsSource 'cached trigger component weak identity expired[\s\S]{0,260}TriggerComponents\.clear\(\)[\s\S]{0,120}TriggerComponentsCaptured = false' `
    'Expired weak component identities must invalidate the cached actor observation.'
Assert-ReplaySourceMatch $diagnosticsSource 'snapshot\.append\("identityValidation = "\)[\s\S]{0,100}snapshot\.append\(identityValidation\)' `
    'Trigger snapshots must expose the component lifetime-validation method.'
Assert-ReplaySourceMatch $diagnosticsSource 'identityValidation = "weakIdentity"[\s\S]{0,2800}identityValidation = "actorMembership"' `
    'Snapshots must distinguish weak identity validation from actor-local membership validation.'
Assert-ReplaySourceMatch $diagnosticsSource 'component->GetName\(\)' `
    'Trigger observations must retain authored component names for box and sphere components.'
Assert-ReplaySourceMatch $diagnosticsSource 'playerIds\.Num\(\) < 0 \|\| playerIds\.Max\(\) < playerIds\.Num\(\)[\s\S]{0,120}playerIds\.Max\(\) > 0 && playerIds\.GetDataPtr\(\) == nullptr[\s\S]{0,300}else[\s\S]{0,100}playerIds\.Num\(\)' `
    'Overlap arrays must accept valid empty TArrays while preserving unavailable malformed-array reporting.'
Assert-ReplaySourceMatch $diagnosticsSource 'components\.Num\(\) < 0 \|\| components\.Max\(\) < components\.Num\(\)[\s\S]{0,120}components\.Max\(\) > 0 && components\.GetDataPtr\(\) == nullptr' `
    'Actor-local component arrays must accept valid empty TArrays.'
Assert-ReplaySourceMatch $diagnosticsSource 'ReportSpawnerTriggerDiscoveryFailureIfChanged\(\)[\s\S]{0,600}g_lastReportedSpawnerTriggerDiscoveryFailureReason = failureReason[\s\S]{0,180}Logf\(' `
    'Trigger discovery failures must log only when the reason changes.'
Assert-ReplaySourceMatch $diagnosticsSource 'FoundableWeakValid\(&component\.Identity\)[\s\S]{0,200}component\.Identity\.Get\(\)[\s\S]{0,180}trigger != component\.Address' `
    'Cached component data must be read only while its weak identity remains valid and points to the captured component.'
Assert-ReplaySourceMatch $diagnosticsSource 'handlerRegistered = true[\s\S]{0,300}handleValid = %s[\s\S]{0,300}fragmentGuidMatches = %s[\s\S]{0,300}savedFinished = %s' `
    'Spawner snapshots must join the handler GUID to a valid Mass handle and matching fragment.'
Assert-ReplaySourceMatch $diagnosticsSource 'GetSpawnerActiveAiCount\(handler, guid\)' `
    'Spawner snapshots must include the native per-GUID active AI count.'
Assert-ReplaySourceMatch $diagnosticsSource 'const auto& playerIds = trigger->PlayerIdsInside;[\s\S]{0,900}TriggerLogic.EnterCount[\s\S]{0,250}TriggerLogic.ExitCount' `
    'Trigger observations must include native player overlap membership and enter/exit counters.'
Assert-ReplaySourceMatch $diagnosticsSource 'SpawnerActivated[\s\S]{0,200}SpawnerTriggersDisabled[\s\S]{0,200}SpawnerSpawnData' `
    'Spawner snapshots must use mapped native activation, trigger-disable, and preset fields.'
Assert-ReplaySourceMatch $diagnosticsSource 'CurrentBurst[\s\S]{0,200}DesiredSpawnCountInBurst[\s\S]{0,200}SpawnStartTimestamp' `
    'Spawner snapshots must include runtime preset initialization and eligibility state.'
Assert-ReplaySourceMatch $diagnosticsSource 'WasResetSpawnerGuid\(guid\)' `
    'Spawner snapshots must distinguish regenerated reset targets from catalog entries outside the reset batch.'
$resetBeginPlayStart = $progressionSource.IndexOf('void FE1Progression::ObserveResetSpawnerBeginPlay')
$resetBeginPlayEnd = $progressionSource.IndexOf('/** Adds copied GUID words once', $resetBeginPlayStart)
if ($resetBeginPlayStart -lt 0 -or $resetBeginPlayEnd -lt 0)
{
    throw 'The reset spawner BeginPlay observation boundary could not be inspected.'
}
$resetBeginPlayBody = $progressionSource.Substring($resetBeginPlayStart, $resetBeginPlayEnd - $resetBeginPlayStart)
Assert-ReplaySourceMatch $resetBeginPlayBody 'ResetBatchApplied[\s\S]{0,100}WasResetSpawnerGuid\(spawnerGuid\)' `
    'Authored reference capture must remain restricted to actors selected by the completed reset batch.'
$resetBeginPlayDebugMatch = [regex]::Match($resetBeginPlayBody, '#ifdef _DEBUG([\s\S]*?)#endif')
if (!$resetBeginPlayDebugMatch.Success)
{
    throw 'The authored reference observation must remain Debug only.'
}
$resetBeginPlayDebug = $resetBeginPlayDebugMatch.Groups[1].Value
Assert-ReplaySourceMatch $resetBeginPlayDebug 'Reset spawner authored reference observed: guid = %08X-%08X-%08X-%08X, bTriggerActive = %s, bActivateOnRefSpawnerFinish = %s, RefSpawnerGuid = %08X-%08X-%08X-%08X' `
    'Debug BeginPlay observations must log the actor GUID, trigger state, and authored reference GUID.'
Assert-ReplaySourceMatch $resetBeginPlayDebug 'massSpawner->bTriggerActive \? "true" : "false"' `
    'Debug BeginPlay observations must read bTriggerActive directly from the live spawner actor.'
Assert-ReplaySourceMatch $resetBeginPlayDebug 'massSpawner->bActivateOnRefSpawnerFinish \? "true" : "false"' `
    'Debug BeginPlay observations must read bActivateOnRefSpawnerFinish directly from the live spawner actor.'
Assert-ReplaySourceMatch $resetBeginPlayDebug 'massSpawner->RefSpawnerGuid' `
    'Debug BeginPlay observations must read the three authored fields directly from the live spawner actor.'
Assert-ReplaySourceMatch $diagnosticsSource 'resetBatchTarget = [\s\S]{0,100}FE1Progression::WasResetSpawnerGuid\(guid\)[\s\S]{0,350}ReadMassSpawnerState\(actorWorld, guid\)' `
    'Subsequent Mass fragment observations must remain correlatable to the BeginPlay dependency record by spawner GUID.'
Assert-ReplaySourceMatch $diagnosticsSource 'finishedGuid = %s, executedGuid = %s' `
    'Spawner snapshots must distinguish the live finished set from the saved executed GUID set.'
Assert-ReplaySourceMatch $diagnosticsSource 'g_spawnerRequestRefreshSeconds >= 5\.0[\s\S]{0,240}RefreshPendingSpawnerRequests\(world\)' `
    'Spawner diagnostics must refresh copied request state at a bounded interval.'
Assert-ReplaySourceMatch $diagnosticsSource 'SpawnRequestGuid' `
    'Pending request ownership must use the existing mapped native spawner GUID.'
Assert-ReplaySourceMatch $diagnosticsSource 'pendingRequests = %llu' `
    'Spawner snapshots must report queued native spawn requests by their owning GUID.'
Assert-ReplaySourceMatch $diagnosticsSource 'bool FE1Diagnostics::SameGuid[\s\S]{0,180}first\.A == second\.A && first\.B == second\.B[\s\S]{0,100}first\.C == second\.C && first\.D == second\.D' `
    'Diagnostic GUID comparisons must use the SDK-compatible word-wise comparison.'
Assert-ReplaySourceMatch $diagnosticsSource 'SameGuid\(entry\.Key\(\), guid\)' `
    'The handler map GUID must use the word-wise helper.'
Assert-ReplaySourceMatch $diagnosticsSource 'SameGuid\(value, guid\)' `
    'The finished GUID sets must use the word-wise helper.'
Assert-ReplaySourceMatch $diagnosticsSource 'SameGuid\(requestCount\.Guid, guid\)' `
    'The copied request GUID must use the word-wise helper.'
Assert-ReplaySourceMatch $diagnosticsSource 'SameGuid\(found->Guid, \*requestGuid\)' `
    'The request map GUID must use the word-wise helper.'
Assert-ReplaySourceAbsent $diagnosticsSource '(?:entry\.Key\(\)|value|requestCount\.Guid|found->Guid)\s*(?:==|!=)\s*(?:guid|\*requestGuid)' `
    'Diagnostic GUID comparisons must not depend on unsupported SDK operators.'
Assert-ReplaySourceMatch $diagnosticsSource 'char state\[1024\][\s\S]{0,700}savedFinished = %s' `
    'The complete Mass spawner state snapshot must fit its formatting buffer.'
Assert-ReplaySourceMatch $diagnosticsSource 'const int required = std::vsnprintf\(nullptr, 0, format, sizingArguments\)[\s\S]{0,500}std::string line\(static_cast<std::size_t>\(required\) \+ 1' `
    'Final diagnostic log lines must allocate enough storage for their formatted contents.'
Assert-ReplaySourceMatch $diagnosticsSource 'const char\* properties\[\].*bTriggerActive.*SpawnerState' `
    'Spawner snapshots must retain the existing actor trigger and handoff-state observations.'
Assert-ReplaySourceMatch $diagnosticsSource 'triggersDisabled = %s[\s\S]{0,350}spawnPermission = unobserved' `
    'Spawner snapshots must report mapped Mass trigger state and identify the remaining unobserved native permission boundary.'
Assert-ReplaySourceMatch $eventBridgeSource '#ifdef _DEBUG\s+FE1Diagnostics::InitializeOrdinarySpawnerObservation' `
    'The diagnostic ModLoader callbacks must initialize only in Debug.'
Assert-ReplaySourceMatch $eventBridgeSource '#ifdef _DEBUG\s+FE1Diagnostics::ObserveOrdinarySpawners\(world, 1\.0f\)' `
    'Spawner sampling must run at the existing bounded observation cadence.'
Assert-ReplaySourceAbsent ($diagnosticsHeader + $diagnosticsSource) 'RegisterOnBeforeDoSpawning|RegisterOnAfterDoSpawning|ResolveNativeAddress|Fingerprint' `
    'Native address resolution and fingerprints must remain outside the diagnostic implementation.'
Assert-ReplaySourceMatch $fingerprintsSource 'ResolveDebugSpawnerFragmentFields[\s\S]{0,1000}FMassEnemySpawnerFragment::bActivated[\s\S]{0,500}FMassEnemySpawnerFragment::bTriggersDisabled[\s\S]{0,500}FMassEnemySpawnerFragment::SpawnData' `
    'Mass activation, trigger-disable, and preset observations must resolve through ordinary mapped field contracts.'
Assert-ReplaySourceAbsent $fingerprintsSource 'MassEnemyAiHandlerSubsystem::ActivateSpawner|0x08DC0C30|0x085F1110|131596.*ActivateSpawner|ActivateSpawner.*131596' `
    'The diagnostics must not ship an unvalidated or build-specific activation hook.'

$combinedSource = @(
    $configHeader,
    $configSource,
    $finaleHeader,
    $finaleSource,
    $nativeHeader,
    $nativeSource,
    $fingerprintsHeader,
    $fingerprintsSource,
    $pluginSource,
    $diagnosticsHeader,
    $diagnosticsSource,
    $eventBridgeSource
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
