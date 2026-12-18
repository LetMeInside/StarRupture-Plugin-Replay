# Checks foundable commit integrity and failure containment source contracts.
param()
$ErrorActionPreference = 'Stop'

$solutionRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$sourceRoot = Join-Path $solutionRoot 'Src'
$foundable = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Regeneration\FoundableRegeneration.cpp') -Raw
$foundableHeader = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Regeneration\FoundableRegeneration.h') -Raw
$coordinator = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Facility\FacilityResetCoordinator.cpp') -Raw
$facility = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1Facility.cpp') -Raw
$runtimeState = Get-Content -LiteralPath (Join-Path $sourceRoot 'Services\Facility\FacilityRuntimeState.h') -Raw
$progression = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1Progression.cpp') -Raw

function Get-FoundableFunctionBody([string] $Source, [string] $Signature)
{
    $match = [regex]::Match($Source, $Signature)
    if (-not $match.Success) { throw "Production method was not found: $Signature" }
    $open = $Source.IndexOf('{', $match.Index + $match.Length)
    if ($open -lt 0) { throw "Method body was not found: $Signature" }
    $depth = 0
    for ($index = $open; $index -lt $Source.Length; $index++)
    {
        if ($Source[$index] -eq '{') { $depth++ }
        if ($Source[$index] -eq '}')
        {
            $depth--
            if ($depth -eq 0) { return $Source.Substring($open, $index - $open + 1) }
        }
    }
    throw "Method body did not close: $Signature"
}

function Assert-FoundableContract([bool] $Condition, [string] $Failure)
{
    if (-not $Condition) { throw $Failure }
}

function Assert-FoundableOrder([string] $Source, [string[]] $Patterns, [string] $Failure)
{
    $previous = -1
    foreach ($pattern in $Patterns)
    {
        $regex = [regex]::new($pattern)
        $match = $regex.Match($Source, [Math]::Max(0, $previous + 1))
        if (-not $match.Success -or $match.Index -le $previous) { throw $Failure }
        $previous = $match.Index
    }
}

$prepare = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::Prepare\('
Assert-FoundableOrder $prepare @('ResolveItems\(world\)', 'ResolveTargets\(world, entityManager\)', 'PrepareResolvedTargets\(world\)') 'Item package loading and registration must finish before Mass targets are borrowed.'
Assert-FoundableContract ($foundableHeader -notmatch 'FCrItemsStorageContainer\* Live') 'Prepared targets must not retain borrowed Mass inventory pointers.'
Assert-FoundableContract ($foundableHeader -match 'PersistentId\s*=' -and $foundableHeader -match 'SpawnerGuid\s*\{' -and $foundableHeader -match 'UsesInputContainer\s*=') 'Prepared target identity must retain PID, GUID, and the original container selection.'
Assert-FoundableContract ($foundableHeader -match 'DeferResidentTarget\([\s\S]{0,180}const std::array<std::uint32_t, 4>& spawnerGuid' -and $foundable -match 'DeferResidentTarget\([\s\S]{0,180}const std::array<std::uint32_t, 4>& spawnerGuid' -and $foundable -match 'DeferResidentTarget\(target, persistentId, expectedGuid') 'Resident deferral declaration, definition, and catalog-array call site must use the same GUID type.'

$stage = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::VerifyStagedInventory\('
Assert-FoundableContract ($stage -match 'GeneratedQuantities') 'Staging must match the successful generated quantities.'
Assert-FoundableContract ($stage -match 'HasItemId' -and $stage -match 'quantity == 0' -and $stage -match 'SameGuid') 'Staging must validate generated item identities and exact empty slots.'
Assert-FoundableContract ($stage -match 'stagedQuantities == target\.GeneratedQuantities') 'Staged item totals must equal the accepted loot and preset operations.'
$insertRow = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::InsertLootRow\('
Assert-FoundableContract ($insertRow -match 'uniform_real_distribution' -and $insertRow -match 'uniform_int_distribution') 'Loot probabilities and quantities must retain their single randomized production roll.'
$capacity = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::IsNativeCapacityExhausted\('
Assert-FoundableContract ($capacity -match 'StorageDisabled' -and $capacity -match 'StorageItemTypeFilter' -and $capacity -match 'hasCompatibleSlot' -and $capacity -match 'count < REPLAY_MAPPED_VALUE\(ItemMaxStack') 'Capacity omissions must require compatible native slots that are all full.'
Assert-FoundableContract ($foundableHeader -match 'CapacityLimitedRows' -and $foundableHeader -match 'OmittedCapacityItems' -and $foundableHeader -match 'Skipped') 'Per-target omitted capacity and skip results must be tracked.'
$insertRow = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::InsertLootRow\('
Assert-FoundableContract ($insertRow -match 'GeneratedQuantities\[row\.ItemClassIndex\] \+= inserted' -and $insertRow -match 'OmittedCapacityItems \+= omitted' -and $insertRow -match 'native inventory insertion failed for a reason other than full compatible slots') 'Rows must preserve partial valid capacity insertion and reject unrelated native insertion failures.'
$prepareTargets = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::PrepareResolvedTargets\('
Assert-FoundableContract ($prepareTargets -match 'SkipTarget\(target, _lastFailureReason\)' -and $prepareTargets -notmatch 'return false;') 'Safely isolated target preparation failures must be skipped while other targets continue.'
$prepareTarget = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::PrepareTarget\('
Assert-FoundableContract ($prepareTarget -notmatch 'IsKnownCapacityLimitedPlacement|HasPreservedCapacityLayout') 'Authored inventory slot count changes must not reject a supported foundable.'
$layout = $foundable.Substring($foundable.IndexOf('static bool HasSameInventoryLayout'))
$layout = Get-FoundableFunctionBody $layout 'static bool HasSameInventoryLayout\('
Assert-FoundableContract ($layout -match 'firstItems\.Num\(\) != secondItems\.Num\(\)' -and $layout -notmatch 'Num\(\) != [12]') 'Inventory slot counts must be compared dynamically from the native inventories.'

$reacquire = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::ReacquireTarget\('
Assert-FoundableContract ($reacquire -match 'ResolveResidentStorage' -and $reacquire -match 'selectedInput != target\.UsesInputContainer') 'Every access must revalidate the exact PID, GUID, built entity, and selected destination.'
$prepareTarget = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::PrepareResolvedTarget\('
Assert-FoundableOrder $prepareTarget @('InitializeTargetInventory\(', 'ResolveResidentStorage\(', 'HasResidentRepresentation\(', 'DeferPreparedTarget\(', 'ReacquireTarget\(', 'PrepareTarget\(') 'Staging initialization and Mass target re-acquisition must bracket the residency check.'
$resolveHelper = $foundable.Substring($foundable.IndexOf('static bool ResolveResidentStorage'))
$resolveHelper = Get-FoundableFunctionBody $resolveHelper 'static bool ResolveResidentStorage\('
Assert-FoundableContract ($resolveHelper -match 'ResolveHandle' -and $resolveHelper -match 'FoundableSpawnerGuid') 'Authoritative resolution must retain bidirectional PID and owning GUID validation.'

$commitTarget = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::CommitTarget\('
Assert-FoundableOrder $commitTarget @('ReacquireTarget\(', 'HasResidentRepresentation\(', 'ReacquireTarget\(', 'HasSameInventoryLayout\(', 'target\.MutationAttempted = true', 'CopyPublishedContents\(', 'ReacquireTarget\(', 'FinalizePublishedInventory\(', 'VerifyTarget\(') 'Publication must use a fresh, nonresident, layout-compatible destination and mark the mutation boundary before native copy.'
$verifyTarget = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::VerifyTarget\('
Assert-FoundableContract ($verifyTarget -match 'ReacquireTarget\(' -and $verifyTarget -match 'HasSameInventoryContents') 'Verification must reacquire authoritative storage and compare the complete staged result.'
Assert-FoundableOrder $verifyTarget @('HasResidentRepresentation\(', 'ReacquireTarget\(', 'HasSameInventoryContents\(') 'Final inventory comparison must follow fresh identity resolution after residency observation.'
Assert-FoundableContract ($verifyTarget -match 'HasSameInventoryLayout' -and $verifyTarget -notmatch 'structuralFailure|return true;[\s\S]*?HasSameInventoryLayout') 'Postpublication layout or slot-count mismatches must report and retire only the affected foundable.'
$inventoryCompare = $foundable.Substring($foundable.IndexOf('static bool HasSameInventoryContents'))
$inventoryCompare = Get-FoundableFunctionBody $inventoryCompare 'static bool HasSameInventoryContents\('
Assert-FoundableContract ($inventoryCompare -match 'HasSameInventoryLayout' -and $inventoryCompare -match 'ItemIdHandle' -and $inventoryCompare -match 'ItemDataBase' -and $inventoryCompare -match 'SimpleItemCount') 'Authoritative comparison must cover layout, item definitions, identities, and quantities.'

$commit = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::Commit\('
Assert-FoundableOrder $commit @('_commitAttempted = true', 'CommitTarget\(', 'SkipTarget\(target, _lastFailureReason\)', 'target\.Committed = true', '\+\+_committed') 'Target publication or content failures must retire only that target; skipped targets must not increment regenerated counts.'
Assert-FoundableContract ($commit -match '_commitAttempted') 'Any partial commit must permanently reject a second batch commit attempt.'
Assert-FoundableContract ($commit -notmatch 'mutationAttempted|structuralFailure' -and $commitTarget -match 'if \(!Native::FinalizePublishedInventory[\s\S]*?return ReportIntegrityFailure') 'Finalize or publication failure must follow the per-target skip path without classifying slot counts as facility-fatal.'
$verifyCommitted = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::VerifyCommitted\('
Assert-FoundableContract ($verifyCommitted -match '_committed \+ _skippedTargets != _targets\.size\(\)' -and $verifyCommitted -match 'if \(target\.Skipped\)' -and $verifyCommitted -match 'SkipTarget\(target, _lastFailureReason\)') 'Post-transition verification must retire failed targets and keep committed plus skipped counts consistent.'
Assert-FoundableContract ($foundable -match 'if \(target\.Committed\)[\s\S]*?--_committed') 'A target that fails final verification must be removed from the successful regenerated count.'
$reportFailure = Get-FoundableFunctionBody $foundable 'bool FoundableRegeneration::ReportIntegrityFailure\('
Assert-FoundableContract ($reportFailure -match 'foundable target operation failed' -and $reportFailure -match 'reason = %s') 'Release diagnostics must report isolated foundable operation failures without labeling loot mismatches as structural corruption.'
$debugRepresentation = Get-FoundableFunctionBody $foundable 'void FoundableRegeneration::DebugObserveReferenceRepresentation\('
Assert-FoundableContract ($debugRepresentation -match 'weakActor\.Get\(\) == actor' -and $debugRepresentation -match 'DebugObserveReferenceInventory') 'The Debug actor observation must match the existing native representation to the catalog target before recording it.'
$restoreHook = Get-FoundableFunctionBody $facility 'void FE1Facility::OnSaveLoaded\('
Assert-FoundableContract ($restoreHook -match 'DebugObserveReferenceInventory[\s\S]{0,200}native save restoration') 'Debug save restoration observation must use the existing save-load callback and remain labeled as a live observation.'
$actorHook = Get-FoundableFunctionBody $facility 'void FE1Facility::ObserveActor\('
Assert-FoundableContract ($actorHook -match 'DebugObserveReferenceRepresentation') 'Debug representation observation must use the existing FE1 actor callback.'
$debugInventory = Get-FoundableFunctionBody $foundable 'void FoundableRegeneration::DebugLogObservedSlots\('
Assert-FoundableContract ($debugInventory -match 'itemDefinition' -and $debugInventory -match 'itemIdentity' -and $debugInventory -match 'quantity') 'Reference observations must log definition, item identity, and quantity per slot.'

$coordinatorCommit = Get-FoundableFunctionBody $coordinator 'bool FacilityResetCoordinator::CommitInfectionAndFoundableBatches\('
Assert-FoundableContract ($coordinatorCommit -match 'if \(!foundables\.Commit\(world\)\)[\s\S]*?return false') 'A failed or partial foundable commit must stop the transaction.'
$finalTransition = Get-FoundableFunctionBody $coordinator 'bool FacilityResetCoordinator::CommitStationAndProgressionTransition\('
Assert-FoundableOrder $finalTransition @('SetForgottenEngineState\(world,[\s\S]*?Inactive', 'VerifyFinalNativeState\(', 'foundables\.VerifyCommitted\(') 'Post-transition foundable verification must run after the native Inactive transition and before success.'

$reset = Get-FoundableFunctionBody $coordinator 'bool FacilityResetCoordinator::ResetRegeneration\('
Assert-FoundableContract ($reset -match 'ResetBatchMutationStarted[\s\S]*?VacancyFailureLatched = true') 'Any post-mutation integrity failure must latch the existing retry containment policy.'
Assert-FoundableContract ($runtimeState -match 'bool VacancyFailureLatched = false;') 'The established facility failure latch must remain the single transaction retry guard.'
$vacancy = Get-FoundableFunctionBody $progression 'FE1Progression::VacancyResetOutcome FE1Progression::RunVacancyRegeneration\('
Assert-FoundableOrder $vacancy @('state\.ResetBatchMutationStarted', 'MutationUncertain', 'FoundableRepresentationRetryPending') 'Mutation failure must be classified before retryable resident deferral.'
$startup = Get-FoundableFunctionBody $progression 'void FE1Progression::AdmitCompletedSaveRegeneration\('
Assert-FoundableContract ($startup -match 'if \(resetApplied\)[\s\S]*?NotifyRegenerationSucceeded') 'A failed commit or post-transition verification must not publish the success notice.'

Write-Output 'Foundable authoritative commit integrity source checks passed.'
