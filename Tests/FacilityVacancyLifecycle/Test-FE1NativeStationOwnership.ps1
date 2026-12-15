# Checks the source boundaries that keep native first-playthrough station ownership intact.
param()

$ErrorActionPreference = 'Stop'
$sourceRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\Src')).Path
$progression = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1Progression.cpp') -Raw
$finale = Get-Content -LiteralPath (Join-Path $sourceRoot 'Facilities\FE1\FE1Finale.cpp') -Raw

function Assert-FE1SourceMatch([string]$Source, [string]$Pattern, [string]$Failure)
{
    if ($Source -notmatch $Pattern) { throw $Failure }
}

function Get-FE1SourceSection([string]$Source, [string]$Start, [string]$End)
{
    $startIndex = $Source.IndexOf($Start, [StringComparison]::Ordinal)
    if ($startIndex -lt 0) { throw "Missing source boundary $Start" }
    $endIndex = $Source.IndexOf($End, $startIndex + $Start.Length, [StringComparison]::Ordinal)
    if ($endIndex -lt 0) { throw "Missing source boundary $End" }
    return $Source.Substring($startIndex, $endIndex - $startIndex)
}

$classification = Get-FE1SourceSection $progression 'FE1Progression::ClassifySavedProgression(' 'FE1Progression::ClassifyOriginalProgression('
Assert-FE1SourceMatch $classification 'globalState\s*==\s*SDK::ECrMegamachineState::Inactive\s*\)\s*\{\s*return ClassifyOriginalProgression\(gameState\)' 'Inactive progression must retain the original route.'

$routing = Get-FE1SourceSection $progression 'void FE1Progression::EvaluatePendingSaveLoad(' 'void FE1Progression::AdmitCompletedSaveRegeneration('
Assert-FE1SourceMatch $routing 'classification\s*==\s*SavedProgressionClassification::RegeneratedReplay\s*\|\|\s*classification\s*==\s*SavedProgressionClassification::IncompleteReplay\s*\)\s*\{\s*HandleIncompleteReplaySaveLoad' 'Only regenerated or incomplete replay records may enter station restoration.'
Assert-FE1SourceMatch $routing 'if\s*\(!IsCompletedSaveEligible\(requestedWorld\)\)\s*\{\s*Replay::FacilityLifecycle::ConsumeSaveLoad[^;]*;\s*return;' 'Ineligible original saves must return without regeneration.'

$armed = Get-FE1SourceSection $finale 'bool FE1Finale::IsFinaleActorInitializationArmed(' 'bool FE1Finale::ShouldIgnoreRestoredActorCallback('
Assert-FE1SourceMatch $armed '_incompleteReplayRestorationPrepared\s*&&\s*facilityState.IncompleteReplayStreamingWatch' 'Station restoration requires an armed replay request.'
$beginPlay = Get-FE1SourceSection $finale 'void FE1Finale::ObserveFacilityTimelineBeginPlay(' '/** Records one exact finale callback'
Assert-FE1SourceMatch $beginPlay 'if\s*\(!IsFinaleActorInitializationArmed\(\)' 'BeginPlay must leave unarmed native stations alone.'

# Guard direct writes while allowing mapped layouts and read-only inspection.
$requiredItemWrite = '(?s)REPLAY_MAPPED_VALUE\s*\(\s*ItemNeededToUnlock\b[^;]*?\)\s*=(?!=)|(?:->|\.)\s*ItemNeededToUnlock\s*=(?!=)|Mapped\s*\.\s*ItemNeededToUnlock\s*\.\s*In\s*\([^;]*?\)\s*=(?!=)'
Get-ChildItem -LiteralPath $sourceRoot -Recurse -File -Include '*.cpp','*.h' | ForEach-Object {
    $relative = $_.FullName.Substring($sourceRoot.Length).TrimStart('\')
    if ($relative -notlike 'Native\*')
    {
        $source = Get-Content -LiteralPath $_.FullName -Raw
        if ($source -match $requiredItemWrite)
        {
            throw "Gameplay code writes the native required-item definition in $relative"
        }
    }
}

Write-Output 'FE1 native station ownership source checks passed.'
