[CmdletBinding()]
param(
    [switch] $UpdateTemplate,
    [switch] $Conductor,
    [string] $Vst3Directory
)

$ErrorActionPreference = 'Stop'
$source = Split-Path -Parent $PSScriptRoot
$reaper = Join-Path $env:ProgramFiles 'REAPER (x64)\reaper.exe'
if ($Vst3Directory) {
    $Vst3Directory = (Resolve-Path -LiteralPath $Vst3Directory).Path
} else {
    $Vst3Directory = Join-Path $source 'build\windows-x64\Atomsphere_artefacts\Release\VST3'
}
$bundle = Join-Path $vst3Directory 'Atomsphere.vst3'
if (-not (Test-Path -LiteralPath $reaper -PathType Leaf)) {
    throw 'REAPER x64 was not found in Program Files.'
}
if (-not (Test-Path -LiteralPath $bundle -PathType Container)) {
    throw 'Build the Release VST3 before running the REAPER check.'
}

$runId = [guid]::NewGuid().ToString('N').Substring(0, 8)
$run = Join-Path $source "build\reaper\$runId"
$null = New-Item -ItemType Directory -Path $run -Force
$profile = Join-Path $run 'reaper.ini'
$report = Join-Path $run 'results.txt'
$splashLog = Join-Path $run 'startup.txt'
$testScript = Join-Path $PSScriptRoot $(if ($Conductor) { 'verify-conductor.lua' } else { 'verify-reaper.lua' })
@"
[REAPER]
vstpath64=$vst3Directory
promptendrec=0
verchk=0
[audioconfig]
mode=4
dummy_srate=48000
dummy_blocksize=256
"@ | Set-Content -LiteralPath $profile -Encoding ascii

# Reuse scan metadata so first launch does not re-scan every installed third-party plug-in.
# Leave Atomsphere out so discovery is exercised on every run.
$existingCache = Join-Path $env:APPDATA 'REAPER\reaper-vstplugins64.ini'
if (Test-Path -LiteralPath $existingCache -PathType Leaf) {
    Get-Content -LiteralPath $existingCache |
        Where-Object { $_ -notmatch '^Atomsphere\.vst3=' } |
        Set-Content -LiteralPath (Join-Path $run 'reaper-vstplugins64.ini') -Encoding utf8
}

function Get-WavePayloadHash([string] $path) {
    $bytes = [IO.File]::ReadAllBytes($path)
    if ([Text.Encoding]::ASCII.GetString($bytes, 0, 4) -ne 'RIFF' -or
        [Text.Encoding]::ASCII.GetString($bytes, 8, 4) -ne 'WAVE') {
        throw "Expected a RIFF WAVE file at $path."
    }
    for ($offset = 12; $offset + 8 -le $bytes.Length; $offset = $dataStart + $length + ($length % 2)) {
        $length = [BitConverter]::ToInt32($bytes, $offset + 4)
        $dataStart = $offset + 8
        if ($length -lt 0 -or $dataStart + $length -gt $bytes.Length) {
            throw "Invalid WAVE chunk at $path."
        }
        if ([Text.Encoding]::ASCII.GetString($bytes, $offset, 4) -ne 'data') { continue }

        $sample = $dataStart
        while ($sample -lt $dataStart + $length -and $bytes[$sample] -eq 0) { $sample++ }
        if ($sample -eq $dataStart + $length) { throw "Offline render is silent at $path." }

        $hash = [Security.Cryptography.SHA256]::Create()
        try { return [BitConverter]::ToString($hash.ComputeHash($bytes, $dataStart, $length)) }
        finally { $hash.Dispose() }
    }
    throw "WAVE audio data was missing at $path."
}

function Invoke-OfflineRender {
    $project = Join-Path $run 'offline.rpp'
    $render = Start-Process -FilePath $reaper -PassThru -WindowStyle Hidden -ArgumentList @(
        '-newinst', '-nosplash', '-noactivate', '-cfgfile', ('"{0}"' -f $profile),
        '-renderproject', ('"{0}"' -f $project))
    try {
        if (-not $render.WaitForExit(25000)) { throw 'The REAPER offline render timed out.' }
        if ($render.ExitCode -ne 0) { throw "REAPER offline render exited with code $($render.ExitCode)." }
        Get-WavePayloadHash (Join-Path $run 'offline.wav')
    } finally {
        if (-not $render.HasExited) { Stop-Process -InputObject $render -ErrorAction SilentlyContinue }
    }
}

$oldTestDir = $env:ATOMSPHERE_REAPER_TEST_DIR
$env:ATOMSPHERE_REAPER_TEST_DIR = $run
$process = $null
"REAPER verification output: $run"
try {
    $process = Start-Process -FilePath $reaper -PassThru -WindowStyle Hidden -ArgumentList @(
        '-newinst', '-new', '-noactivate', '-cfgfile', ('"{0}"' -f $profile),
        '-splashlog', ('"{0}"' -f $splashLog), ('"{0}"' -f $testScript))
    # The routing suite records an additional real-time pass for Motion.
    $deadline = [DateTime]::UtcNow.AddSeconds(100)
    while ([DateTime]::UtcNow -lt $deadline) {
        if (Test-Path -LiteralPath $report) {
            $lines = @(Get-Content -LiteralPath $report)
            if ($lines -match '^FAIL ') {
                $lines | Write-Output
                throw 'REAPER verification failed.'
            }
            if ($lines -contains 'PASS') {
                $lines | Where-Object { $_ -ne 'PASS' } | Write-Output
                Stop-Process -InputObject $process
                $process.WaitForExit()
                $firstHash = Invoke-OfflineRender
                Move-Item -LiteralPath (Join-Path $run 'offline.wav') -Destination (Join-Path $run 'offline-first.wav')
                $secondHash = Invoke-OfflineRender
                if ($firstHash -ne $secondHash) { throw 'The two offline audio renders differed.' }
                $offlineResult = if ($Conductor) { 'Conductor offline render: two non-silent WAVs with the same recorded MIDI had identical audio samples.' }
                                 else { 'Custom-key Journey offline render: two non-silent 62-second WAVs had identical audio samples.' }
                $offlineResult | Add-Content -LiteralPath $report
                $offlineResult
                if ($UpdateTemplate) {
                    $templateDirectory = Join-Path $source 'templates\reaper'
                    $null = New-Item -ItemType Directory -Path $templateDirectory -Force
                    $template = if ($Conductor) { 'Atomsphere-Conductor.rpp' } else { 'Atomsphere-Bass.rpp' }
                    Copy-Item -LiteralPath (Join-Path $run $template) -Destination $templateDirectory
                }
                return
            }
        }
        if ($process.HasExited) { throw 'The isolated REAPER process exited before reporting a result.' }
        Start-Sleep -Milliseconds 300
    }
    if (Test-Path -LiteralPath $report) { Get-Content -LiteralPath $report }
    if (Test-Path -LiteralPath $splashLog) { Get-Content -LiteralPath $splashLog -Tail 12 }
    throw 'Timed out waiting for the isolated REAPER check.'
} finally {
    $env:ATOMSPHERE_REAPER_TEST_DIR = $oldTestDir
    if ($process -and -not $process.HasExited) {
        Stop-Process -InputObject $process -ErrorAction SilentlyContinue
    }
}
