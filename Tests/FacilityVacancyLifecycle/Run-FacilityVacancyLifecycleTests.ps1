param()

$ErrorActionPreference = 'Stop'

$testDirectory = $PSScriptRoot
$repositoryRoot = (Resolve-Path (Join-Path $testDirectory '..\..')).Path
$vswherePath = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'

if (-not (Test-Path -LiteralPath $vswherePath -PathType Leaf))
{
    throw "Visual Studio discovery utility was not found: $vswherePath"
}

$installationPath = & $vswherePath -latest -products '*' `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
    -property installationPath

if ($LASTEXITCODE -ne 0 -or [string]::IsNullOrWhiteSpace($installationPath))
{
    throw 'No Visual Studio installation with the MSVC x86/x64 tools was found.'
}

$vsDevCommand = Join-Path $installationPath 'Common7\Tools\VsDevCmd.bat'

if (-not (Test-Path -LiteralPath $vsDevCommand -PathType Leaf))
{
    throw "Visual Studio developer environment initializer was not found: $vsDevCommand"
}

$productionSource = Join-Path $repositoryRoot 'Src\Services\Facility\FacilityVacancyLifecycle.cpp'
$recoveryPolicySource = Join-Path $repositoryRoot 'Src\Services\Gameplay\PlayerRecoveryPolicy.cpp'
$productionIncludeDirectory = Join-Path $repositoryRoot 'Src'
$testSource = Join-Path $testDirectory 'FacilityVacancyLifecycleTests.cpp'
$testStubDirectory = Join-Path $testDirectory 'Stubs'
$outputDirectory = Join-Path ([System.IO.Path]::GetTempPath()) "Replay-FacilityVacancyLifecycle-$PID"
$executablePath = Join-Path $outputDirectory 'FacilityVacancyLifecycleTests.exe'

New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null

$compileCommand = 'call "' + $vsDevCommand + '" -arch=x64 -host_arch=x64 >nul && cd /d "' `
    + $outputDirectory + '" && cl.exe /nologo /std:c++20 /EHsc /I"' + $testStubDirectory `
    + '" /I"' + $productionIncludeDirectory + '" /Fe"FacilityVacancyLifecycleTests.exe" "' `
    + $testSource + '" "' + $productionSource + '" "' + $recoveryPolicySource + '"'

& $env:ComSpec /d /c $compileCommand

if ($LASTEXITCODE -ne 0)
{
    throw "MSVC compilation failed with exit code $LASTEXITCODE. Outputs are in $outputDirectory"
}

& $executablePath

if ($LASTEXITCODE -ne 0)
{
    throw "Lifecycle regression checks failed with exit code $LASTEXITCODE. Outputs are in $outputDirectory"
}

$performanceTestSource = Join-Path $testDirectory 'DebugPerformanceInstrumentationTests.cpp'
$performanceSource = Join-Path $productionIncludeDirectory 'Services\Diagnostics\DebugPerformanceInstrumentation.cpp'
$pluginInterfaceDirectory = 'C:\Modding\StarRupture\StarRupture-Plugin-SDK\include'
$performanceExecutable = Join-Path $outputDirectory 'DebugPerformanceInstrumentationTests.exe'
$performanceCompileCommand = 'call "' + $vsDevCommand + '" -arch=x64 -host_arch=x64 >nul && cd /d "' `
    + $outputDirectory + '" && cl.exe /nologo /std:c++20 /EHsc /MDd /D_DEBUG /I"' + $pluginInterfaceDirectory `
    + '" /I"' + $productionIncludeDirectory + '" /Fe"DebugPerformanceInstrumentationTests.exe" "' `
    + $performanceTestSource + '" "' + $performanceSource + '"'

& $env:ComSpec /d /c $performanceCompileCommand

if ($LASTEXITCODE -ne 0)
{
    throw "Performance instrumentation regression compilation failed with exit code $LASTEXITCODE. Outputs are in $outputDirectory"
}

& $performanceExecutable

if ($LASTEXITCODE -ne 0)
{
    throw "Performance instrumentation regression checks failed with exit code $LASTEXITCODE. Outputs are in $outputDirectory"
}

& (Join-Path $testDirectory 'Test-FE1NativeStationOwnership.ps1')
& (Join-Path $testDirectory 'Test-FE1EventAlienSuppression.ps1')
& (Join-Path $testDirectory 'Test-PerformanceInstrumentation.ps1')
& (Join-Path $testDirectory 'Test-FoundableCommitIntegrity.ps1')
