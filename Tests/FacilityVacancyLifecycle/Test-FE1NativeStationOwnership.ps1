# Checks Milestone 1 source contracts that are independently testable without a production build.
param()
$ErrorActionPreference = 'Stop'
$solutionRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$sourceRoot = Join-Path $solutionRoot 'Src'
$progression = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1Progression.cpp') -Raw
$policy = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1CompletedSavePolicy.h') -Raw
$bridge = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Facility\FacilityEventBridge.cpp') -Raw
$facility = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1Facility.cpp') -Raw
$coordinator = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Facility\FacilityResetCoordinator.cpp') -Raw
$resetHeader = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Facility\FacilityResetCoordinator.h') -Raw
$finale = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1Finale.cpp') -Raw
$timelineDevice = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Regeneration\TimelineDeviceRegeneration.cpp') -Raw
$runtimeState = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Facility\FacilityRuntimeState.h') -Raw
$vacancyLifecycle = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Facility\FacilityVacancyLifecycle.cpp') -Raw

function Assert-FE1SourceMatch([string] $Source, [string] $Pattern, [string] $Failure)
{
    if ($Source -notmatch $Pattern) { throw $Failure }
}
function Assert-FE1SourceAbsent([string] $Source, [string] $Pattern, [string] $Failure)
{
    if ($Source -match $Pattern) { throw $Failure }
}
function Assert-FE1SourceOrder([string] $Source, [string[]] $Patterns, [string] $Failure)
{
    $previous = -1
    foreach ($pattern in $Patterns)
    {
        $match = [regex]::Match($Source, $pattern)
        if (-not $match.Success -or $match.Index -le $previous) { throw $Failure }
        $previous = $match.Index
    }
}

Assert-FE1SourceMatch $policy 'ClassifyCompletedSave\(bool globalActive,\s*bool exactStationRecord, State state, bool activated\)' 'Completed-save policy must use only the approved four semantic inputs.'
Assert-FE1SourceMatch $policy 'globalActive\s*&&\s*exactStationRecord\s*&&\s*activated\s*&&\s*state\s*==\s*State::Running' 'Completed-save policy must require Active and the exact activated Running station record.'
Assert-FE1SourceAbsent $policy 'checkpoint|wave.?door|PendingFinaleHandoff|IsTerminalCheckpoint' 'Checkpoint, wave-door, and handoff classification concepts are obsolete.'
Assert-FE1SourceAbsent $progression 'IsTerminalCheckpoint|IsTerminalStationCheckpoint|PublishTerminalStationCheckpoint|CheckpointReached\s*\(|SaveMachineState\s*\(' 'Progression must not publish or classify completion by a terminal checkpoint.'
Assert-FE1SourceAbsent $bridge 'ValidatePendingLocalCompletion' 'Completion polling for terminal station-record publication must be absent.'
Assert-FE1SourceAbsent $facility 'ObserveFacilityTimelineBeginPlay' 'FE1 facility integration must not observe finale BeginPlay for resident restoration.'
Assert-FE1SourceMatch $progression 'CommitNativeCompletionCycle\s*\([^;]+;|CommitNativeCompletionCycle\(' 'Accepted native completion must update the cycle at the native event boundary.'
Assert-FE1SourceMatch $progression 'IsCompletedStationRecord\(SDK::UWorld\* world,\s*const SDK::FMegamachineTimelineDeviceSaveData& record\)' 'The production completed-save consumer must use the migrated semantic record check.'
Assert-FE1SourceMatch $progression 'NativeApi::ReadForgottenEngineState\(world, &nativeState\)' 'Classification must read native megamachine progression.'
Assert-FE1SourceMatch $progression 'completed-save eligibility accepted classification=.*native-global=Active exact-station=' 'Debug production diagnostics must record the native evidence for completed-save admission.'
Assert-FE1SourceMatch $progression 'completed-save eligibility rejected reason=' 'Production diagnostics must record completed-save rejection and its evidence.'
Assert-FE1SourceAbsent $progression 'PrepareVacancyFinale|PrepareFinaleReplayForWorld|ObserveReplayCellResidency|PrepareIncompleteReplayRestoration|CommitUnloadedFinaleRecord' 'Save-load and cooldown consumers must not invoke resident restoration or synthetic station writes.'
Assert-FE1SourceMatch $progression 'coordinator\.ResetRegeneration\(world(?:,\s*true)?\)' 'Startup and cooldown callers must use the single complete regeneration operation.'
Assert-FE1SourceAbsent $progression 'ResetOrdinarySpawnerBatch|NotifyRegenerationSucceeded\(world\)\s*;\s*return' 'No legacy ordinary-only reset operation or unverified success path may remain.'
Assert-FE1SourceMatch $resetHeader 'bool ResetRegeneration\(' 'The coordinator must expose one complete regeneration operation.'
Assert-FE1SourceAbsent $resetHeader 'ResetOrdinarySpawnerBatch|PrepareVacancyFinale|CommitUnloadedFinaleRecord' 'The coordinator must not expose obsolete partial or restoration operations.'
Assert-FE1SourceMatch $coordinator 'station\.Commit\(\)' 'The exact Control Station record must be removed through TimelineDeviceRegeneration.'
Assert-FE1SourceMatch $coordinator 'station\.RefreshAfterMapMutation\(gameState,\s*_plan\.TimelineDeviceGuid\)' 'The station snapshot must be revalidated after backup generator removal in the shared map.'
Assert-FE1SourceMatch $coordinator 'station\.VerifyTargetAbsent\(\).*generator\.VerifyTargetAbsent\(\)' 'Both device records must be absent before and after the global transition.'
Assert-FE1SourceMatch $coordinator 'NativeApi::SetForgottenEngineState\(world,\s*SDK::ECrMegamachineState::Inactive\)' 'The mapped native setter must apply Inactive as the final regeneration mutation.'
Assert-FE1SourceMatch $coordinator 'ResetLastCompletedStage = ResetMutationStage::Complete;\s*_state\.ResetBatchApplied = true' 'Complete-operation success must be published only after final verification.'
Assert-FE1SourceMatch $coordinator 'ResetBatchMutationStarted = true;[\s\S]{0,180}ApplyFinishedSpawnerReset' 'The failure boundary must be marked before the first possible native write.'
Assert-FE1SourceMatch $coordinator 'VacancyFailureLatched = true;[\s\S]{0,220}ResetMutationStageName' 'Partial native mutation must latch retries and report the last completed stage.'
Assert-FE1SourceMatch $coordinator 'VerifyFinalNativeState\([^;]+;|return VerifyFinalNativeState' 'The coordinator must verify the native final state after the setter.'
Assert-FE1SourceMatch $coordinator 'if \(!NativeApi::SetForgottenEngineState\([\s\S]{0,180}return false;' 'Setter failure must fail the operation after a possible native write.'
Assert-FE1SourceMatch $coordinator 'if \(!verified\)[\s\S]{0,220}return false;' 'Post-write verification failure must suppress complete-operation success.'
Assert-FE1SourceMatch $coordinator 'if \(!facilityState\.ResetBatchApplied && facilityState\.ResetBatchMutationStarted\)[\s\S]{0,180}VacancyFailureLatched = true' 'Any failed operation after mutation begins must latch further automatic retries.'
Assert-FE1SourceMatch $progression 'if \(resetApplied\)[\s\S]{0,240}NotifyRegenerationSucceeded' 'Save-load success notification must follow complete coordinator verification.'
Assert-FE1SourceMatch $progression 'if \(resetOutcome != VacancyResetOutcome::Succeeded\)[\s\S]{0,420}return;' 'Cooldown failure and deferral must not publish regeneration success.'
Assert-FE1SourceMatch $timelineDevice 'RefreshAfterMapMutation|VerifyTargetAbsent' 'TimelineDeviceRegeneration must validate exact map removal and target absence.'
Assert-FE1SourceMatch $coordinator 'station\.VerifyUnrelatedEntries\(\)' 'Final verification must confirm unrelated native map entries remain preserved.'
 $localCommit = $coordinator.Substring($coordinator.IndexOf('bool FacilityResetCoordinator::CommitTimelineAndOrdinaryReset'))
Assert-FE1SourceOrder $localCommit @(
    'ApplyFinishedSpawnerReset\(',
    'CommitDoorAndTimelineDeviceReset\('
) 'Ordinary spawner reset and door/generator reset are out of the approved order.'
$regenerationBody = $coordinator.Substring($coordinator.IndexOf('bool FacilityResetCoordinator::PrepareAndApplyRegenerationBatches'))
Assert-FE1SourceOrder $regenerationBody @(
    'CommitInfectionAndFoundableBatches\(',
    'massSpawner\.Commit\(',
    'RetireFinaleMassSpawners\(',
    'CommitStationAndProgressionTransition\('
) 'The infection, Mass, Control Station, and progression reset stages are out of the approved order.'
$finalTransition = $coordinator.Substring($coordinator.IndexOf('bool FacilityResetCoordinator::CommitStationAndProgressionTransition'))
Assert-FE1SourceOrder $finalTransition @(
    'station\.RefreshAfterMapMutation\(',
    'station\.Commit\(',
    'station\.VerifyTargetAbsent\(',
    'NativeApi::SetForgottenEngineState\(',
    'VerifyFinalNativeState\('
) 'Control Station removal, final progression mutation, and verification are out of order.'
Assert-FE1SourceMatch $finale '!state\.ResetBatchApplied' 'Regeneration notification must require complete-operation success.'
Assert-FE1SourceMatch $finale '#include "Services/Regeneration/SpawnerRegeneration\.h"' 'FE1Finale must include the complete SpawnerRegeneration definition directly.'
Assert-FE1SourceMatch $progression '#include "Services/Regeneration/SpawnerRegeneration\.h"' 'FE1Progression must include its returned SpawnerRegeneration type directly.'
Assert-FE1SourceAbsent $runtimeState 'IncompleteReplayRestoration|FinaleRecovery|FinaleRestorationGeneration|BorrowedFinaleLevel|QueuedFinaleActor|ResidentFinale' 'Runtime state must not retain obsolete resident restoration machinery.'
Assert-FE1SourceMatch $runtimeState 'VacancyFailureLatched = false; // Cleared when BeginWorld starts a new transient world-load lifetime\.' 'The failure latch must be documented as transient to a world load.'
Assert-FE1SourceMatch $vacancyLifecycle 'VacancyFailureLatched = false;' 'A new world-load lifetime must clear the transient failure latch.'
Assert-FE1SourceMatch $coordinator 'automatic retries latched for this world load' 'Failure-latch diagnostics must match the world-load lifetime.'
Assert-FE1SourceAbsent $coordinator 'latched for this process' 'Failure-latch diagnostics must not claim process-lifetime persistence.'
Assert-FE1SourceAbsent $finale 'PrepareIncompleteReplayRestoration|ResumePendingFinaleHandoff|BeginFinaleContinuation|PrepareFinaleReplayForWorld|ObserveReplayCellResidency|CommitUnloadedFinaleRecord|ResidentParent|ResidentChild|SetResidentStation' 'The finale service must contain no deferred resident restoration path.'

$removedArchitecture = 'PrepareIncompleteReplayRestoration|ResumePendingFinaleHandoff|BeginFinaleContinuation|PrepareFinaleReplayForWorld|ObserveReplayCellResidency|CommitUnloadedFinaleRecord|IncompleteReplayRestoration|FinaleRecovery|FinaleRestorationGeneration|BorrowedFinaleLevel|QueuedFinaleActorInitialization|PristineParent|PristineChild|ResidentParentTimeline|ResidentChildTimeline|RestorationHandoff'
Get-ChildItem -LiteralPath $sourceRoot -Recurse -File -Include '*.cpp','*.h' | ForEach-Object {
    $relative = $_.FullName.Substring($sourceRoot.Length).TrimStart('\')
    $source = Get-Content -LiteralPath $_.FullName -Raw
    if ($source -match $removedArchitecture) { throw "Obsolete deferred resident restoration architecture remains in $relative" }
}

# Protect native required-item definitions from writes outside approved native initialization.
$requiredItemWrite = '(?s)REPLAY_MAPPED_VALUE\s*\(\s*ItemNeededToUnlock\b[^;]*?\)\s*=(?!=)|(?:->|\.)\s*ItemNeededToUnlock\s*=(?!=)|Mapped\s*\.\s*ItemNeededToUnlock\s*\.\s*In\s*\([^;]*?\)\s*=(?!=)'
Get-ChildItem -LiteralPath $sourceRoot -Recurse -File -Include '*.cpp','*.h' | ForEach-Object {
    $relative = $_.FullName.Substring($sourceRoot.Length).TrimStart('\')
    if ($relative -notlike 'Native\*') {
        $source = Get-Content -LiteralPath $_.FullName -Raw
        if ($source -match $requiredItemWrite) { throw "Gameplay code writes the native required-item definition in $relative" }
    }
}
Write-Output 'FE1 semantic completion and source integration checks passed.'
