# Checks native lifecycle and radiation source contracts without a production build.
param()
$ErrorActionPreference = 'Stop'
$solutionRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$sourceRoot = Join-Path $solutionRoot 'Src'
$progression = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1Progression.cpp') -Raw
$diagnostics = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1Diagnostics.cpp') -Raw
$inspection = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Facility\FacilityInspection.cpp') -Raw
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
$nativeApiHeader = Get-Content -LiteralPath (Join-Path $sourceRoot 'Native\NativeApi.h') -Raw
$fingerprintsHeader = Get-Content -LiteralPath (Join-Path $sourceRoot 'Native\Fingerprints.h') -Raw
$plugin = Get-Content -LiteralPath (Join-Path $sourceRoot 'plugin.cpp') -Raw
$project = Get-Content -LiteralPath (Join-Path $solutionRoot 'Src\Replay.vcxproj') -Raw
$recoveryCatalog = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1PlayerRecoveryCatalog.h') -Raw
$recoveryService = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Gameplay\PlayerRecoveryService.cpp') -Raw
$recoveryPolicy = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Gameplay\PlayerRecoveryPolicy.cpp') -Raw
$recoveryProvider = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1VacancyOccupancyProvider.cpp') -Raw
$restorationService = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Gameplay\PlayerRestorationService.cpp') -Raw
$configSource = Get-Content -LiteralPath (Join-Path $sourceRoot 'Config\Config.cpp') -Raw
$eventBridge = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Facility\FacilityEventBridge.cpp') -Raw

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

Assert-FE1SourceMatch $policy 'ClassifyCompletedSave\(bool nativeStateKnown,\s*State nativeState, bool replicationHelperAvailable, State replicatedState\)' 'Completed-save policy must depend only on known matching native and replicated progression.'
$completedPolicy = $policy.Substring($policy.IndexOf('Classification ClassifyCompletedSave'))
$completedMethodEnd = $completedPolicy.IndexOf('    /** Distinguishes')
$completedMethod = $completedPolicy.Substring(0, $completedMethodEnd)
Assert-FE1SourceMatch $completedMethod 'nativeStateKnown\s*&&\s*replicationHelperAvailable[\s\S]{0,180}nativeState == State::Active\s*&& replicatedState == State::Active' 'Only consistent native and replicated Active may classify as completed.'
Assert-FE1SourceAbsent $completedMethod 'station|radiation|State::Running|activated' 'Active completion classification must not depend on station or radiation fields.'
Assert-FE1SourceMatch $policy 'ClassifyInactiveProgression\(bool globalInactive,\s*bool replicatedInactive,\s*std::int32_t radiation,\s*bool exactStationClaimsCompletion\)' 'Inactive progression must classify from the native radiation field.'
Assert-FE1SourceMatch $progression 'ReadNativeRadiationLevel\(world, &radiation\)[\s\S]{0,1800}ClassifyInactiveSavedProgression\(gameState, radiation\)' 'Inactive progression must use authoritative radiation and allow a missing station record.'
$savedClassification = $progression.Substring($progression.IndexOf('FE1Progression::ClassifySavedProgression'))
Assert-FE1SourceOrder $savedClassification @(
    'FE1CompletedSavePolicy::ClassifyCompletedSave\(',
    'return completedClassification;',
    'ReadNativeRadiationLevel\(world, &radiation\)'
) 'Consistent Active must complete classification before any radiation read; radiation remains limited to Inactive classification.'
Assert-FE1SourceMatch $progression 'ClassifyInactiveSavedProgression\([\s\S]{0,900}stationRecordAvailable = ReadStationRecord\(gameState, &stationRecord\)' 'Inactive progression must treat an absent station record as no completion claim.'
Assert-FE1SourceMatch $progression 'ReadNativeRadiationLevel\([\s\S]{0,700}GetWorldSubsystem\(world, subsystemClass\)[\s\S]{0,250}RadiationBordersCurrentLevel\.In\(subsystem\)' 'Radiation acquisition must use the generic reflected lookup and the native radiation field.'
Assert-FE1SourceAbsent $nativeApi 'ReadRadiationLevel|GetRadiationBordersSubsystem' 'NativeApi must not contain radiation-specific acquisition or state-reading logic.'
Assert-FE1SourceMatch $nativeApi 'GetWorldSubsystem\(SDK::UWorld\* world,\s*SDK::UClass\* subsystemClassObject\)' 'NativeApi may expose only the generic reflected world-subsystem resolver.'
Assert-FE1SourceMatch $progression 'CaptureLocalCompletionRecord\([\s\S]{0,5000}stationRecordAvailable = ReadStationRecord\(gameState, &record\)[\s\S]{0,1800}LocalCompletionPriorGlobalCompletionKnown = true' 'Completion capture must accept a loaded regenerated cycle when its station record is absent before native forwarding.'
Assert-FE1SourceAbsent $progression 'station == nullptr[\s\S]{0,700}ReadStationRecord\(gameState, &record\)\s*\|\|\s*record == nullptr' 'A station record must not be required before forwarding native completion.'
Assert-FE1SourceMatch $progression 'using DeviceState = decltype\(SDK::FMegamachineTimelineDeviceSaveData::State\);[\s\S]{0,800}== DeviceState::Running' 'Saved station state must use its declared native device-state enum.'
Assert-FE1SourceAbsent $progression 'SDK::ECrTimelineState::Running' 'Timeline playback state must not be used to classify saved device state.'
Assert-FE1SourceMatch $policy 'ToPresentationClassification\(\s*Classification classification\)' 'Initial presentation classification must follow the production native-save classification.'
Assert-FE1SourceMatch $policy 'IsStartupCompletedSaveEligible\(bool startupCompletedSaveClassification,\s*bool authoritative,\s*bool initializedForWorld,\s*bool sameWorld\)' 'Startup reset admission must use only its cached classification and world lifetime.'
Assert-FE1SourceMatch $policy 'CompletedPlaythrough\s*=\s*1' 'Completed saved progression must use hosting independent terminology.'
Assert-FE1SourceAbsent $policy 'CompletedLocalPlaythrough|LocalPlaythrough' 'Saved progression classification must not encode a hosting environment.'
Assert-FE1SourceAbsent $progression 'CompletedLocalPlaythrough|LocalPlaythrough' 'Progression consumers and diagnostics must not encode a hosting environment.'
Assert-FE1SourceMatch $policy 'AcceptNativeCompletion\(CompletionMessageClassification capturedClassification' 'Native completion acceptance must use a testable production policy.'
Assert-FE1SourceMatch $progression 'ClassifyPlaythroughAtReadiness\s*\(\s*SDK::UWorld\* world\)' 'World classification must be established at experience readiness.'
${readinessStart} = $progression.IndexOf('FE1Progression::ClassifyPlaythroughAtReadiness')
${readinessEnd} = $progression.IndexOf('bool FE1Progression::ObserveLocalCompletion', $readinessStart)
if (${readinessStart} -lt 0 -or ${readinessEnd} -le ${readinessStart})
{
    throw 'Readiness classifier source could not be isolated for the hosting independence contract.'
}
${readinessClassifier} = $progression.Substring(${readinessStart}, ${readinessEnd} - ${readinessStart})
Assert-FE1SourceMatch ${readinessClassifier} 'ClassifySavedProgression\(world\)' 'Saved progression meaning must be read independently of runtime authority.'
Assert-FE1SourceAbsent ${readinessClassifier} 'AllowsGameplayMutation|IsAuthority|ActorRole|MODLOADER_CLIENT_BUILD|MODLOADER_SERVER_BUILD' 'Runtime authority and executable target must not alter saved progression classification.'
Assert-FE1SourceMatch $progression 'if \(state\.ProgressionClassificationInitialized[\s\S]{0,100}return state\.PlaythroughClassification;[\s\S]{0,300}ClassifySavedProgression\(world\)' 'Experience readiness must classify each loaded world only once.'
Assert-FE1SourceMatch $policy 'return authoritative && initializedForWorld && sameWorld\s*&& startupCompletedSaveClassification;' 'Runtime authority must still gate startup mutation admission after hosting independent classification.'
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
Assert-FE1SourceAbsent $progression 'ClassifyActiveSavedProgression|HasCompletedStationEvidence|IsCompletedStationRecord' 'Active progression classification must not be wrapped in obsolete station-based helpers.'
Assert-FE1SourceMatch $progression 'NativeApi::ReadForgottenEngineState\(world, &nativeState\)' 'Classification must read native megamachine progression.'
Assert-FE1SourceMatch $progression 'FE1 startup completed save admission %s: startupEligibility = %s,[\s\S]{0,240}presentation = %s,[\s\S]{0,150}classificationReady = %s' 'Startup diagnostics must describe cached startup eligibility without relabeling it as current native state.'
Assert-FE1SourceMatch $progression 'FE1 current native completion preflight %s: nativeGlobal = %s, replicatedGlobal = %s, replicationHelper = %s' 'Shared preflight diagnostics must report native and replicated progression independently of mutation records.'
Assert-FE1SourceAbsent $progression 'nativeClassification = %s, presentation = %s, nativeGlobal = %s' 'Startup diagnostics must not reconstruct current native classification from cached presentation state.'
Assert-FE1SourceMatch $progression 'bool FE1Progression::HasCurrentCompletedNativeState\(SDK::UWorld\* world\)[\s\S]{0,1300}FE1CompletedSavePolicy::ClassifyCompletedSave\(\s*nativeStateKnown, nativeState, helper != nullptr, replicatedState\)' 'The shared coordinator must use the same production native/replicated Active predicate as startup classification.'
Assert-FE1SourceAbsent $progression 'ClassifyActiveSavedProgression|HasCompletedStationEvidence|IsCompletedStationRecord' 'No duplicate station-based completion predicate may remain.'
Assert-FE1SourceMatch $finale 'InspectNativeRegenerationTransactionState[\s\S]{0,1500}HasCurrentCompletedNativeState\(world\)[\s\S]{0,650}ReadStationRecord\(gameState, &record\)[\s\S]{0,650}RadiationLevel' 'Finale transaction preflight must reuse the shared completion predicate and separately require the exact station record and radiation.'
Assert-FE1SourceAbsent $finale 'InspectNativeRegenerationTransactionState\([\s\S]{0,1800}TimelineDeviceState|TimelineDeviceActivated|IsCompletedStationRecord' 'Station operational state and activation must not gate regeneration preflight.'
Assert-FE1SourceAbsent $progression 'PrepareVacancyFinale|PrepareFinaleReplayForWorld|ObserveReplayCellResidency|PrepareIncompleteReplayRestoration|CommitUnloadedFinaleRecord' 'Save-load and cooldown consumers must not invoke resident restoration or synthetic station writes.'
Assert-FE1SourceMatch $progression 'coordinator\.ResetRegeneration\(world(?:,\s*true)?\)' 'Startup and cooldown callers must use the single complete regeneration operation.'
Assert-FE1SourceMatch $progression 'const FacilityResetPlan& FE1Progression::ResetPlan\(\)[\s\S]{0,800}HasCurrentCompletedNativeState,[\s\S]{0,100}HasSharedRegenerationAdmission' 'The FE1 plan must bind shared native preflight to current completion evidence, not startup eligibility.'
Assert-FE1SourceAbsent $progression 'ResetPlan\(\)[\s\S]{0,900}IsStartupCompletedSaveEligible' 'The startup-only completed-save gate must not be installed in the shared coordinator plan.'
Assert-FE1SourceMatch $resetHeader 'bool \(\*HasCompletedNativeState\)\(SDK::UWorld\* world\)' 'The coordinator plan must expose one current native-state predicate.'
Assert-FE1SourceAbsent $resetHeader 'IsResetEligible|IsStartupCompletedSaveEligible' 'The shared coordinator contract must not carry a startup-only eligibility predicate.'
Assert-FE1SourceMatch $coordinator 'if \(_plan\.HasCompletedNativeState == nullptr[\s\S]{0,180}!_plan\.HasCompletedNativeState\(world\)\)[\s\S]{0,180}current native completion evidence' 'Every shared coordinator attempt must require the current completed native state.'
Assert-FE1SourceAbsent $coordinator 'CompletedSaveAdmissionEligible|IsStartupCompletedSaveEligible|IsCompletedSaveEligible' 'The shared coordinator must not consult startup classification.'
$startupAdmission = $progression.Substring($progression.IndexOf('void FE1Progression::EvaluatePendingSaveLoad'))
Assert-FE1SourceOrder $startupAdmission @(
    'IsStartupCompletedSaveEligible\(requestedWorld\)',
    'IsCompletedSaveAdmissionReady\(requestedWorld\)',
    'AdmitCompletedSaveRegeneration\(requestedWorld\)'
) 'Startup reset must retain its one-time eligibility gate before shared preflight.'
$cooldownAdmission = $progression.Substring($progression.IndexOf('void FE1Progression::OnRegenerationCooldownAdmission'))
Assert-FE1SourceOrder $cooldownAdmission @(
    'IsCurrentTicket\(facilityState, ticket\)',
    'HasPendingRestoration\(ticket.World\)',
    'AreResetRelevantCellsUnloaded\(ticket.World\)',
    'RunAdmittedRegenerationCooldown\(ticket\)'
) 'Cooldown admission must retain ticket, restoration and residency gates before shared preflight.'
Assert-FE1SourceMatch $progression 'RunAdmittedRegenerationCooldown\([\s\S]{0,500}RunVacancyRegeneration\(ticket.World\)' 'Cooldown regeneration must enter the shared coordinator path.'
Assert-FE1SourceMatch $progression 'HasSharedRegenerationAdmission\([\s\S]{0,600}CanAuthorizeRegeneration\(snapshot\.RosterComplete,[\s\S]{0,180}HasPendingRestoration\(world\)[\s\S]{0,120}AreResetRelevantCellsUnloaded\(world\)' 'Shared admission must preserve authoritative Outside occupancy, restoration, and cell residency safeguards.'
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
Assert-FE1SourceMatch $configSource 'DisableDoorResets[\s\S]{0,180}Skip facility door regeneration, Red Keycard restrictions, and player recovery from restricted areas' 'The existing Debug option description must name all three behaviors it disables.'
$ordinaryResetCommit = $coordinator.Substring($coordinator.IndexOf('bool FacilityResetCoordinator::CommitTimelineAndOrdinaryReset'))
Assert-FE1SourceMatch $ordinaryResetCommit 'ApplyFinishedSpawnerReset\([\s\S]{0,700}_state\.ResetLastCompletedStage = ResetMutationStage::OrdinarySpawners' 'DisableDoorResets must not gate ordinary enemy spawner regeneration.'
Assert-FE1SourceAbsent $ordinaryResetCommit 'if \(!disableDoorResets\)[\s\S]{0,300}ApplyFinishedSpawnerReset' 'Ordinary enemy spawner regeneration must not be conditional on DisableDoorResets.'
Assert-FE1SourceMatch $progression 'if \(resetApplied\)[\s\S]{0,700}NotifyRegenerationSucceeded' 'Save-load success notification must follow complete coordinator verification.'
Assert-FE1SourceMatch $progression 'if \(resetOutcome != VacancyResetOutcome::Succeeded\)[\s\S]{0,420}return;' 'Cooldown failure and deferral must not publish regeneration success.'
Assert-FE1SourceMatch $timelineDevice 'RefreshAfterMapMutation|VerifyTargetAbsent' 'TimelineDeviceRegeneration must validate exact map removal and target absence.'
Assert-FE1SourceMatch $timelineDevice '_targetPresent = targetIndex >= 0;[\s\S]{0,350}if \(!_targetPresent \|\| !_targetValueKnown\)[\s\S]{0,100}return false;' 'A missing required device record must fail preparation before any reset mutation.'
Assert-FE1SourceMatch $timelineDevice 'state == _targetState && time == _targetTime\s*&& activated == _targetActivated' 'Station activation and operational fields must remain part of snapshot revalidation, not semantic admission.'
Assert-FE1SourceMatch $coordinator 'stationDevice\.ValidatePreparedState\(\)' 'Control Station snapshots must be revalidated before mutation.'
Assert-FE1SourceMatch $coordinator 'timelineDevice\.ValidatePreparedState\(\)' 'Generator snapshots must be revalidated before mutation.'
Assert-FE1SourceMatch $coordinator 'station\.VerifyUnrelatedEntries\(\)' 'Final verification must confirm unrelated native map entries remain preserved.'
$preparationBody = $coordinator.Substring($coordinator.IndexOf('bool FacilityResetCoordinator::PrepareAndApplyRegenerationBatches'))
Assert-FE1SourceOrder $preparationBody @(
    'stationDevice\.Prepare\(gameState\)',
    'PrepareRegenerationBatches\(',
    'CommitTimelineAndOrdinaryReset\('
) 'Required Control Station and generator records must be prepared before the first native write.'
$coordinatorAdmission = $coordinator.Substring($coordinator.IndexOf('bool FacilityResetCoordinator::IsNativeResetAdmissionReady'))
Assert-FE1SourceOrder $coordinatorAdmission @(
    '_plan\.HasCompletedNativeState\(world\)',
    '_plan\.PreflightFinaleMassRetirement\(world\)'
) 'The shared coordinator must reject Inactive before entering the mutation path.'
$attemptAdmission = $coordinator.Substring($coordinator.IndexOf('bool FacilityResetCoordinator::AdmitOrdinarySpawnerBatch'))
Assert-FE1SourceOrder $attemptAdmission @(
    'IsNativeResetAdmissionReady\(world\)',
    'ApplyAdmittedReset\('
) 'Coordinator native-state admission must precede all mutation entry paths.'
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
    'CommitAndVerifyStationRemoval\(',
    'NativeApi::SetForgottenEngineState\(',
    'VerifyFinalNativeState\('
) 'Control Station removal, final progression mutation, and verification are out of order.'
$stationRemoval = $coordinator.Substring($coordinator.IndexOf('bool FacilityResetCoordinator::CommitAndVerifyStationRemoval'))
Assert-FE1SourceOrder $stationRemoval @(
    'station\.RefreshAfterMapMutation\(',
    'station\.Commit\(',
    'station\.VerifyTargetAbsent\(',
    'generator\.VerifyTargetAbsent\('
) 'Control Station removal and both timeline record absence checks are out of order.'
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
Assert-FE1SourceMatch $radiationService 'ShouldSuppressDecrease\(current, requestedLevel\)[\s\S]{0,300}return;[\s\S]{0,180}REPLAY_PERF_FORWARD\(replayPerformanceScope, _original\(subsystem, requestedLevel\)\);' 'The detour must suppress lower requests and forward equal or higher requests unchanged.'
Assert-FE1SourceMatch $radiationService 'current = %d, requested = %d' 'Release diagnostics must report both levels for suppressed reductions.'
Assert-FE1SourceAbsent $radiationService 'SetRadiationLevelImmediately|ReplayConfig|FacilityLifecycle|FirstPlaythrough|SubsequentPlaythrough|Cooldown|Occupancy' 'Radiation protection must remain independent of other Replay gameplay state and leave save restoration untouched.'
Assert-FE1SourceMatch $fingerprints 'SR_FIELD\([\s\S]{0,200}UCrRadiationBordersSubsystem, CurrentRadiationLevel, 0\)' 'The native current radiation field must use the mapped field contract.'
Assert-FE1SourceMatch $fingerprints 'UCrRadiationBordersSubsystem::SetRadiationLevel"[\s\S]{0,180}0x07873C80' 'Client CL-131596 setter locator must use the PDB-verified native function entry point.'
Assert-FE1SourceMatch $fingerprints 'UCrRadiationBordersSubsystem::SetRadiationLevel"[\s\S]{0,180}0x07117F80' 'Server CL-131596 setter locator must use the approved native address.'
Assert-FE1SourceAbsent $fingerprints '0x07867BD0' 'The obsolete Client address must not be used as the radiation setter locator.'
Assert-FE1SourceMatch $nativeApiHeader 'using SetRadiationLevelFunction = void\(__fastcall\*\)\(\s*SDK::UCrRadiationBordersSubsystem\*,\s*std::int32_t\);' 'The mapped radiation setter must retain the native subsystem and requested int32 argument ABI.'
Assert-FE1SourceMatch $nativeApi 'UCrRadiationBordersSubsystem::SetRadiationLevel", functions\.SetRadiationLevel != nullptr' 'Radiation setter must participate in required native binding readiness.'
Assert-FE1SourceMatch $plugin 'RadiationProtectionService::Initialize\(g_self\)' 'Radiation protection must be initialized in production startup.'
Assert-FE1SourceMatch $plugin 'RadiationProtectionService::Shutdown\(g_self\)' 'Radiation protection hook must retire during plugin shutdown.'
Assert-FE1SourceMatch $project 'Services\\Progression\\RadiationProtectionService\.cpp' 'Production project must compile the radiation hook implementation.'

Assert-FE1SourceAbsent ($nativeApi + $nativeApiHeader + $fingerprints + $fingerprintsHeader) 'GetCrMegamachinesSubsystem|UWorld::GetSubsystem<UCrMegamachinesSubsystem>' 'The unresolved direct template-specialization binding must be fully removed.'
Assert-FE1SourceMatch $fingerprints 'SR_PARAMS_SIZE\(SubsystemBlueprintLibrary, GetWorldSubsystem\)' 'World subsystem lookup must map its reflected live parameter block.'
Assert-FE1SourceMatch $fingerprints 'SR_PARAM\(SubsystemBlueprintLibrary, GetWorldSubsystem, ContextObject\)[\s\S]{0,180}SR_PARAM\(SubsystemBlueprintLibrary, GetWorldSubsystem, Class_0\)[\s\S]{0,180}SR_PARAM\(SubsystemBlueprintLibrary, GetWorldSubsystem, ReturnValue\)' 'World subsystem lookup must map all three reflected parameters.'
Assert-FE1SourceMatch $nativeApi 'PluginMap::ParamsBlockOf\([\s\S]{0,220}GetWorldSubsystemSize' 'Subsystem lookup must use the mapped parameter block.'
Assert-FE1SourceMatch $nativeApi 'std::memcpy\(context, &world, sizeof\(world\)\)' 'Subsystem lookup must pass the caller-supplied authoritative world as ContextObject.'
Assert-FE1SourceMatch $nativeApi 'TSubclassOf<SDK::UWorldSubsystem> subsystemClass\(subsystemClassObject\)' 'Subsystem lookup must request the native UCrMegamachinesSubsystem class through its UWorldSubsystem base type.'
Assert-FE1SourceMatch $nativeApi 'PluginMap::Call\(library, function, parameters\)' 'Subsystem lookup must invoke the reflected library function through PluginMap.'
Assert-FE1SourceMatch $nativeApi 'GetMegamachinesSubsystem\(world\)' 'Both native progression accessors must use the shared reflected lookup.'

Assert-FE1SourceMatch $recoveryCatalog '313\.0, 403\.0, 910\.0, 475\.0' 'Level 1 recovery must use one static facility-aligned bounding box spanning the restricted zone.'
Assert-FE1SourceMatch $recoveryCatalog 'Definition\(\),[\s\S]{0,500}level1Regions, -4933\.841378579185, 432066\.45658972464,[\s\S]{0,120}23\.582173493385458, -6\.31882434332326' 'Level 1 must reuse the existing facility-aligned coordinate system.'
Assert-FE1SourceMatch $recoveryCatalog '19548\.745848, 436796\.396364[\s\S]{0,40}7593\.009154' 'Level 1 recovery must use the owner-provided exact destination.'
if ([regex]::Matches($recoveryCatalog, '0xE3981523u, 0x4CA1BD94u, 0x176167A4u, 0x7100C537u').Count -ne 2) { throw 'Both recovery regions must use the existing Control Room door as their shared progression evidence.' }
Assert-FE1SourceMatch $recoveryService 'State_Outside[\s\S]{0,300}DoorOutsideState\.In' 'When the Control Room cell is absent, recovery must use its mapped native saved door state.'
Assert-FE1SourceMatch $recoveryService '(?m)^\s*auto savedDoor = savedDoors\.Find\(' 'The mapped saved-door lookup must keep the SDK TMap iterator mutable for mapped field access.'
Assert-FE1SourceAbsent $recoveryService 'const auto savedDoor = savedDoors\.Find\(' 'The mapped saved-door iterator must not be const.'
Assert-FE1SourceMatch $recoveryService 'exitDoor->GetState\(\)' 'When resident, the Control Room door must use its live native state.'
Assert-FE1SourceMatch $recoveryService 'cellName != definition\.ExitDoorCell[\s\S]{0,180}LevelActorsField\.In\(level\)' 'Recovery door lookup must filter the authored cell before enumerating its actors.'
Assert-FE1SourceMatch $recoveryService 'cellName == definition\.DestinationCell' 'Destination-cell residency must be checked separately from Control Room door evidence.'
Assert-FE1SourceMatch $recoveryService 'inspectRecoveryCell = rootPositionKnown && insideRegion;[\s\S]{0,180}inspectRecoveryCell\s*&& FindExitDoor' 'Recovery must not enumerate FE1 levels or the Control Room actor list for a player outside a qualified recovery region.'
Assert-FE1SourceMatch $recoveryService 'nativeGameState != nullptr && inspectRecoveryCell' 'Recovery must avoid repeated native door-map lookups when the player is outside recovery regions.'
Assert-FE1SourceMatch $recoveryService 'for \(const PlayerRecoveryDefinition& definition : definitions\)[\s\S]{0,8000}evidence\.InsideRegion = insideRegion;[\s\S]{0,1600}PlayerRecoveryPolicy::Decide\(evidence\)' 'Recovery must classify all configured regions and pass inside/outside evidence through the original lifecycle policy.'
Assert-FE1SourceMatch $recoveryService 'PendingCandidates\(\)\[pendingIndex\][\s\S]{0,1000}pendingCandidate\.QualifiedRegion' 'The existing pending candidate must carry its qualified recovery region into each observation.'
Assert-FE1SourceMatch $recoveryService 'Contains\(\*qualifiedRegion,[\s\S]{0,240}insideRegion = insideHorizontalRegion;' 'A retained candidate must remain eligible through transient vertical displacement while horizontal exit remains observable.'
Assert-FE1SourceMatch $recoveryService 'evidence\.ExecutionReady = positionInsideRegion && destinationLevelResident;' 'Native teleport must wait for both restored in-bounds position and destination-cell residency.'
Assert-FE1SourceMatch $recoveryService 'qualifiedRegion == nullptr && matchedDefinition != nullptr[\s\S]{0,180}doorEvidence == PlayerRecoveryDoorEvidence::NoPower[\s\S]{0,180}RetainQualifiedRegion' 'Recovery eligibility must be retained only after saved-arrival or completed-restoration region evidence with the shared NoPower condition.'
Assert-FE1SourceAbsent $recoveryService 'if \(!insideRegion\)[\s\S]{0,120}return PlayerRecoveryCandidateDecision::Retire' 'Outside membership alone must not bypass restoration readiness in the lifecycle policy.'
Assert-FE1SourceMatch $recoveryService 'reconnect recovery candidate armed[\s\S]{0,100}controllerId = %llu, reason = player joined' 'Debug diagnostics must report when a recovery candidate is armed.'
Assert-FE1SourceMatch $recoveryService 'else if \(_world != world \|\| _worldLoadIdentity != worldLoadIdentity\)[\s\S]{0,500}#ifdef _DEBUG\s+if \(ReplayConfig::ReadDisableDoorResets\(FacilityLifecycle::RuntimeSelf\(\)\)\)\s*\{\s*return false;\s*\}\s+#endif\s+bool relocated = false;\s+std::size_t pendingIndex = 0;' 'DisableDoorResets must bypass both restricted-area recovery definitions before processing candidates and only in Debug.'
Assert-FE1SourceMatch $progression '#ifdef _DEBUG\s+if \(ReplayConfig::ReadDisableDoorResets\(FacilityLifecycle::RuntimeSelf\(\)\)\)[\s\S]{0,100}return false;' 'DisableDoorResets must continue to bypass the red keycard restriction in Debug.'
Assert-FE1SourceAbsent $restorationService 'ReadDisableDoorResets' 'The recovery bypass must not affect normal saved-position restoration.'
Assert-FE1SourceAbsent $recoveryProvider 'ReadDisableDoorResets' 'DisableDoorResets must not disable player occupancy tracking.'
Assert-FE1SourceMatch $recoveryService 'reconnect recovery candidate retired[\s\S]{0,160}reason = %s' 'Debug diagnostics must report candidate retirement with its reason.'
Assert-FE1SourceAbsent $recoveryService 'PlayerRecoveryGate|Keycard|RestrictKeycard|GetActorBounds|SegmentCrossesDoorBounds|DoorBlocksDestinationPath' 'Recovery must remain a single-door NoPower policy with static geometry.'
Assert-FE1SourceMatch $recoveryProvider 'PlayerRecoveries\)' 'Recovery must receive the two configured spatial rules without a keycard callback.'
Assert-FE1SourceMatch $recoveryPolicy 'std::any_of\(definition\.Regions\.begin\(\)' 'Recovery admission must execute the shared static geometry policy.'
Assert-FE1SourceMatch $recoveryService 'std::chrono::seconds reportPeriod\(5\)' 'Unresolved recovery observations must retain the five-second diagnostic rate without a sample limit.'
Assert-FE1SourceMatch $recoveryCatalog 'Definition\(\),[\s\S]{0,500}level1Regions' 'The existing Control Room recovery rule must remain registered alongside Level 1 recovery.'
Assert-FE1SourceMatch $configSource 'g_readAfter = now \+ std::chrono::seconds\(1\);' 'The config polling deadline must be rearmed after a loader config read.'
Assert-FE1SourceMatch $eventBridge 'ShouldRunBoundedObservations\(deltaSeconds\)[\s\S]{0,400}ObservePendingDebug\(world\)' 'Debug pending-restoration sampling must share the bounded gameplay observation cadence.'
Assert-FE1SourceMatch $restorationService 'IsActorInWorld\(pawn, _world\)[\s\S]{0,120}!NeedsFacilityProtection\(pawn\)' 'A saved destination outside FE1 must no longer keep the recovery barrier unresolved after native transform arrival.'
Assert-FE1SourceMatch $restorationService 'NeedsSavedPositionArrival\(entry\.Destination, entry\.SavedPositionKnown,[\s\S]{0,1000}positionError <= 2\.0[\s\S]{0,300}entry\.Arrived = true' 'An outside saved position must retire its recovery barrier only after the pawn reaches the native saved transform.'
Assert-FE1SourceMatch $restorationService 'SavedPositionX = position\.X[\s\S]{0,120}SavedPositionY = position\.Y[\s\S]{0,80}SavedPositionZ = position\.Z' 'Restoration must retain the native saved transform for arrival qualification.'
Assert-FE1SourceMatch $progression 'g_nativeSpawnerClassMatches\.find\(actor->Class\)[\s\S]{0,260}FoundableWeakValid\(&cached->second\.Identity\)[\s\S]{0,140}return cached->second\.Matches' 'Spawner class matches must be reused only while their native weak object identity remains valid.'
Assert-FE1SourceMatch $progression 'NativeSpawnerClassMatch\{identity, matches\}' 'Spawner cache entries must retain both positive and negative class results.'
Assert-FE1SourceMatch $progression 'CacheNativeSpawnerClassMatch\(actor->Class, matches\)[\s\S]{0,160}void FE1Progression::CacheNativeSpawnerClassMatch[\s\S]{0,200}FacilityInspection::TryCaptureWeakIdentity\(classObject, &identity\)' 'Spawner class cache entries must capture an already assigned native serial before insertion.'
Assert-FE1SourceMatch $diagnostics 'g_accessPanelClassMatches\.find\(actor->Class\)[\s\S]{0,280}FoundableWeakValid\(&cached->second\.Identity\)' 'Debug panel classifications must reuse a class result only while its native weak object identity remains valid.'
Assert-FE1SourceMatch $diagnostics 'AccessPanelClassMatch\{identity, isAccessPanel\}' 'Debug panel cache entries must retain both positive and negative class results.'
Assert-FE1SourceMatch $diagnostics 'bool isAccessPanel = actor->Class->GetName\(\) == AccessPanelClassName;' 'Uncached Debug panel classification must preserve the existing class name comparison.'
Assert-FE1SourceMatch $diagnostics 'FacilityInspection::TryCaptureWeakIdentity\(actor->Class, &identity\)[\s\S]{0,180}g_accessPanelClassMatches\.emplace\(actor->Class' 'Debug panel cache entries must capture an already assigned native serial before insertion.'
Assert-FE1SourceMatch $inspection 'std::memcpy\(&serialNumber, item\.Pad_8 \+ 8, sizeof\(serialNumber\)\)[\s\S]{0,350}candidate\.ObjectIndex = objectIndex[\s\S]{0,180}FoundableWeakValid\(&candidate\)' 'Weak identity capture must use the existing FUObjectItem serial and native weak validator without serial allocation.'
Assert-FE1SourceMatch $inspection 'if \(serialNumber == 0\)[\s\S]{0,80}return false;' 'Classes without an allocated native weak serial must remain uncached instead of receiving a fabricated identity.'
Assert-FE1SourceMatch $inspection 'chunks\[chunkIndex\]\[itemIndex\][\s\S]{0,100}item\.Object != object' 'Weak identity capture must resolve one current indexed object slot without enumerating UObject records.'
Assert-FE1SourceMatch $progression 'g_nativeSpawnerClassMatches\.erase\(cached\)[\s\S]{0,120}' 'A stale or reused class address must be evicted before reclassification.'
Assert-FE1SourceMatch $diagnostics 'g_accessPanelClassMatches\.erase\(cached\)[\s\S]{0,120}' 'A stale or reused diagnostic class address must be evicted before reclassification.'
Assert-FE1SourceMatch $eventBridge 'FE1Progression::ClearClassClassificationCache\(\);[\s\S]{0,120}FE1Diagnostics::ClearClassClassificationCache\(\);' 'Class classification caches must be retired at the existing world teardown and plugin shutdown boundaries.'
if ([regex]::Matches($bridge, 'FE1Progression::ClearClassClassificationCache\(\);[\s\S]{0,120}FE1Diagnostics::ClearClassClassificationCache\(\);').Count -lt 2)
{
    throw 'Both world teardown and plugin shutdown must retire the class classification caches.'
}
Assert-FE1SourceMatch $eventBridge 'HandleActorBeginPlay\(void\* actor\)[\s\S]{0,180}EntryPoint::ActorBeginPlay' 'Actor callback timing must use the shared entry point measurement.'
Assert-FE1SourceMatch $eventBridge 'bounded observation work measured at %s: calls = %llu, totalMs = %.2f' 'Existing bounded observation timing must remain visible after actor timing moves to the shared entry point report.'
Assert-FE1SourceMatch $configSource 'const auto now = std::chrono::steady_clock::now\(\);[\s\S]{0,300}g_readAfter = now \+ std::chrono::seconds\(1\);' 'General.Enabled loader reads must be bounded by the existing one-second refresh cadence.'
Assert-FE1SourceMatch $eventBridge 'if \(!bridge\.ShouldRunBoundedObservations\(deltaSeconds\)\)[\s\S]{0,400}PlayerRestorationService::ObservePendingDebug\(world\);' 'Pending restoration diagnostics must share the existing one-second observation cadence.'
Assert-FE1SourceMatch $restorationService 'FE1PlayerRecoveryCatalog::Definitions\(\)' 'Pending restoration diagnostics must classify static recovery geometry for both the Control Room and Level 1.'
Assert-FE1SourceAbsent $recoveryService 'GetActorBounds|SegmentCrossesDoorBounds|DoorBlocksDestinationPath' 'Softlock recovery geometry must remain statically authored without runtime collision-bound reconstruction.'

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
