[CmdletBinding()]
param(
    [string] $JuceArchive,
    [switch] $CoreOnly
)

$ErrorActionPreference = 'Stop'
$source = Split-Path -Parent $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere -PathType Leaf)) {
    throw 'Visual Studio Installer was not found.'
}

$visualStudio = & $vswhere -latest -version '[18.0,19.0)' -products '*' `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $visualStudio) {
    throw 'Install the Desktop development with C++ workload in Visual Studio 2026.'
}

$cmake = Join-Path $visualStudio 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
if (-not (Test-Path -LiteralPath $cmake -PathType Leaf)) {
    $cmake = (Get-Command cmake.exe -ErrorAction Stop).Source
}

$preset = if ($CoreOnly) { 'windows-x64-core' } else { 'windows-x64' }
$configure = @('--preset', $preset, "-DCMAKE_GENERATOR_INSTANCE=$visualStudio")
if ($JuceArchive -and -not $CoreOnly) {
    $archivePath = (Resolve-Path -LiteralPath $JuceArchive).Path.Replace('\', '/')
    $configure += "-DATOMSPHERE_JUCE_ARCHIVE=$archivePath"
} else {
    $configure += '-UATOMSPHERE_JUCE_ARCHIVE'
}

Push-Location -LiteralPath $source
try {
    & $cmake @configure
    if ($LASTEXITCODE -ne 0) { throw "CMake configuration failed with exit code $LASTEXITCODE." }

    & $cmake --build --preset "$preset-release"
    if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE." }

    if ($CoreOnly) {
        Get-Item -LiteralPath 'build/windows-x64-core/Release/atomsphere_cli.exe'
    } else {
        Get-Item -LiteralPath 'build/windows-x64/Atomsphere_artefacts/Release/VST3/Atomsphere.vst3'
    }
} finally {
    Pop-Location
}
