# Checks native lifecycle and radiation source contracts without a production build.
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
$network = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Presentation\CompletionPresentationNetwork.cpp') -Raw
$networkProtocol = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Presentation\CompletionPresentationProtocol.h') -Raw
$radiationService = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Progression\RadiationProtectionService.cpp') -Raw
$radiationPolicy = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Progression\RadiationProtectionPolicy.h') -Raw
$fingerprints = Get-Content -LiteralPath (Join-Path $sourceRoot 'Native\Fingerprints.cpp') -Raw
$nativeApi = Get-Content -LiteralPath (Join-Path $sourceRoot 'Native\NativeApi.cpp') -Raw
$plugin = Get-Content -LiteralPath (Join-Path $sourceRoot 'plugin.cpp') -Raw
$project = Get-Content -LiteralPath (Join-Path $solutionRoot 'Src\Replay.vcxproj') -Raw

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
Assert-FE1SourceMatch $policy 'ClassifyInactiveProgression\(bool globalInactive,\s*bool replicatedInactive,\s*std::int8_t radiation,\s*bool exactStationClaimsCompletion\)' 'Inactive progression must use the approved native-state and exact radiation classification.'
Assert-FE1SourceMatch $progression 'using DeviceState = decltype\(SDK::FMegamachineTimelineDeviceSaveData::State\);[\s\S]{0,800}== DeviceState::Running' 'Saved station state must use its declared native device-state enum.'
Assert-FE1SourceAbsent $progression 'SDK::ECrTimelineState::Running' 'Timeline playback state must not be used to classify saved device state.'
Assert-FE1SourceMatch $policy 'ToPresentationClassification\(\s*Classification classification\)' 'Initial presentation classification must follow the production native-save classification.'
Assert-FE1SourceMatch $policy 'IsCompletedSaveEligible\(bool completedSaveClassification,\s*bool authoritative,\s*bool initializedForWorld,\s*bool sameWorld\)' 'Startup reset admission must use the production semantic save classification and world lifetime.'
Assert-FE1SourceMatch $policy 'AcceptNativeCompletion\(CompletionMessageClassification capturedClassification' 'Native completion acceptance must use a testable production policy.'
Assert-FE1SourceMatch $progression 'ClassifyPlaythroughAtReadiness\s*\(\s*SDK::UWorld\* world\)' 'World classification must be established at experience readiness.'
Assert-FE1SourceMatch $progression 'if \(state\.ProgressionClassificationInitialized[\s\S]{0,100}return state\.PlaythroughClassification;[\s\S]{0,300}ClassifySavedProgression\(world\)' 'Experience readiness must classify each loaded world only once.'
Assert-FE1SourceMatch $bridge 'ClassifyPlaythroughAtReadiness\(world\)' 'Initial synchronization must classify only after experience readiness.'
Assert-FE1SourceMatch $progression 'ProgressionClassificationInitialized\s*&&\s*state\.PlaythroughClassificationWorld\s*==\s*world' 'Runtime classification reads must use the cached world-scoped result.'
Assert-FE1SourceMatch $progression 'CompletedSaveAdmissionEligible = false;[\s\S]{0,180}CompletionMessageClassification::SubsequentPlaythrough' 'Successful regeneration must establish subsequent classification before notification.'
Assert-FE1SourceAbsent $progression 'RegenerationAttemptIdentity\s*!=\s*0\s*&&\s*!state\.VacancyCycleComplete' 'Loaded regenerated saves must not need a reset attempt identity for Red Keycard restriction.'
Assert-FE1SourceMatch $progression 'bool FE1Progression::IsRedKeycardReplayArmed\(SDK::UWorld\* world\)[\s\S]{0,900}state\.VacancyWorld == world && !state\.VacancyCycleComplete[\s\S]{0,160}ReadPlaythroughClassification\(world\)[\s\S]{0,100}SubsequentPlaythrough' 'Red Keycard restriction must consume transient classification and stop after accepted completion.'
Assert-FE1SourceMatch $progression 'LocalCompletionPriorClassification[\s\S]{0,1000}return state\.PlaythroughClassification' 'Native completion must retain its captured pre-completion classification.'
Assert-FE1SourceMatch $vacancyLifecycle 'state\.VacancyCycleComplete = true;' 'Native completion must mark its cycle complete.'
Assert-FE1SourceMatch $progression 'PendingLocalCompletionWorldLoadIdentity = state\.WorldLoadIdentity;[\s\S]{0,160}PendingCompletionDepartureQualified = false;' 'The native completion boundary must open the existing pending-departure safeguard before forwarding.'
Assert-FE1SourceMatch $vacancyLifecycle 'MarkPendingCompletionDeparture\(state\);' 'Aggregate Outside transitions must be retained while native completion forwards.'
Assert-FE1SourceAbsent $vacancyLifecycle 'if \(attemptIdentity == 0\)[\s\S]{0,100}RegenerationAttemptIdentity = NextIdentity' 'A loaded regenerated cycle must not fabricate a regeneration attempt identity.'
Assert-FE1SourceMatch $networkProtocol 'PlaythroughStateUpdate::Regeneration' 'The existing transport must keep genuine regeneration as a distinct update.'
Assert-FE1SourceMatch $network 'PublishSuccessfulRegeneration\(SDK::UWorld\* world\)' 'Successful reset must reuse the existing presentation transport.'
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
Assert-FE1SourceMatch $progression 'if \(resetApplied\)[\s\S]{0,700}NotifyRegenerationSucceeded' 'Save-load success notification must follow complete coordinator verification.'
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

Assert-FE1SourceMatch $radiationPolicy 'return requestedLevel < currentLevel;' 'Radiation protection must suppress only lower requests.'
Assert-FE1SourceMatch $radiationService 'Mapped\.RadiationBordersCurrentLevel\.In\(\s*subsystem\s*\)' 'The radiation guard must read the mapped field from the actual detour subsystem.'
Assert-FE1SourceMatch $radiationService 'ShouldSuppressDecrease\(current, requestedLevel\)[\s\S]{0,300}return;[\s\S]{0,180}_original\(subsystem, requestedLevel\);' 'The detour must suppress lower requests and forward equal or higher requests unchanged.'
Assert-FE1SourceMatch $radiationService 'current=%d requested=%d' 'Release diagnostics must report both levels for suppressed reductions.'
Assert-FE1SourceAbsent $radiationService 'SetRadiationLevelImmediately|ReplayConfig|FacilityLifecycle|FirstPlaythrough|SubsequentPlaythrough|Cooldown|Occupancy' 'Radiation protection must remain independent of other Replay gameplay state and leave save restoration untouched.'
Assert-FE1SourceMatch $fingerprints 'SR_FIELD\([\s\S]{0,200}UCrRadiationBordersSubsystem, CurrentRadiationLevel, 0\)' 'The native current radiation field must use the mapped field contract.'
Assert-FE1SourceMatch $fingerprints 'UCrRadiationBordersSubsystem::SetRadiationLevel"[\s\S]{0,180}0x07867BD0' 'Client CL-131596 setter locator must use the approved native address.'
Assert-FE1SourceMatch $fingerprints 'UCrRadiationBordersSubsystem::SetRadiationLevel"[\s\S]{0,180}0x07117F80' 'Server CL-131596 setter locator must use the approved native address.'
Assert-FE1SourceMatch $nativeApi 'UCrRadiationBordersSubsystem::SetRadiationLevel", functions\.SetRadiationLevel != nullptr' 'Radiation setter must participate in required native binding readiness.'
Assert-FE1SourceMatch $plugin 'RadiationProtectionService::Initialize\(g_self\)' 'Radiation protection must be initialized in production startup.'
Assert-FE1SourceMatch $plugin 'RadiationProtectionService::Shutdown\(g_self\)' 'Radiation protection hook must retire during plugin shutdown.'
Assert-FE1SourceMatch $project 'Services\\Progression\\RadiationProtectionService\.cpp' 'Production project must compile the radiation hook implementation.'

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
