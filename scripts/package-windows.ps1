[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $Tag,
    [string] $BuildDir = 'build/vst3',
    [switch] $CheckOnly
)

$ErrorActionPreference = 'Stop'
if ((Get-Content CMakeLists.txt -Raw) -notmatch 'project\(Atomsphere\s+VERSION\s+(\d+\.\d+\.\d+)\s') {
    throw 'Cannot read the Atomsphere project version'
}
$version = $Matches[1]
if ($Tag -cne "v$version") { throw "Expected v$version, got $Tag" }
if ($CheckOnly) { return }

$bundle = "$BuildDir/Atomsphere_artefacts/Release/VST3/Atomsphere.vst3"
$resources = "$bundle/Contents/Resources"
$metadata = Get-Content "$resources/moduleinfo.json" -Raw | ConvertFrom-Json
if ($metadata.Version -ne $version) { throw 'VST3 version mismatch' }
foreach ($file in @("$bundle/Contents/x86_64-win/Atomsphere.vst3",
                    "$resources/Fonts/Inter-OFL.txt", "$resources/Fonts/SpaceGrotesk-OFL.txt")) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing $file" }
}

$stage = New-Item -ItemType Directory -Path "$BuildDir/package-$([guid]::NewGuid())"
Copy-Item $bundle $stage.FullName -Recurse
Copy-Item LICENSE.md "$stage/LICENCE.txt"
Copy-Item docs/windows-install.txt "$stage/README.txt"
$juce = "$BuildDir/_deps/juce-src"
$sdk = "$juce/modules/juce_audio_processors_headless/format_types/VST3_SDK"
$graphics = "$juce/modules/juce_graphics"
@(
    'Font licences are included under Atomsphere.vst3/Contents/Resources/Fonts.'
    Get-Content "$juce/LICENSE.md" -Raw
    'Steinberg VST3 SDK'
    Get-Content "$sdk/LICENSE.txt" -Raw
    'Additional notices for libraries bundled with JUCE'
    'This software is based in part on the work of the Independent JPEG Group.'
    'HarfBuzz'
    Get-Content "$graphics/fonts/harfbuzz/COPYING" -Raw
    'SheenBidi'
    Get-Content "$graphics/unicode/sheenbidi/LICENSE" -Raw
    'LunaSVG'
    Get-Content "$graphics/drawables/lunasvg/LICENSE" -Raw
    'PlutoVG'
    Get-Content "$graphics/drawables/lunasvg/plutovg/LICENSE" -Raw
    'libpng'
    Get-Content "$graphics/image_formats/pnglib/LICENSE" -Raw
    'libwebp'
    Get-Content "$graphics/image_formats/libwebp/COPYING" -Raw
    'zlib'
    Get-Content "$juce/modules/juce_core/zip/zlib/LICENSE" -Raw
) | Set-Content "$stage/THIRD-PARTY-NOTICES.txt" -Encoding utf8

$zip = "build/Atomsphere-$version-Windows-x64.zip"
Compress-Archive -Path "$stage/*" -DestinationPath $zip -Force
Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::OpenRead((Resolve-Path $zip).Path)
try {
    foreach ($name in 'LICENCE.txt', 'THIRD-PARTY-NOTICES.txt', 'Atomsphere.vst3/Contents/x86_64-win/Atomsphere.vst3') {
        if (!$archive.GetEntry($name).Length) { throw "Missing or empty ZIP entry: $name" }
    }
} finally {
    $archive.Dispose()
}
$hash = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  $(Split-Path $zip -Leaf)" | Set-Content "$zip.sha256" -Encoding ascii
