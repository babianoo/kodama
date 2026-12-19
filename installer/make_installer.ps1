# Makes the Windows installer, Kodama-Setup-<version>.exe, from a release
# build (README.md, "Building"): build-dist with kodama.exe,
# jitendex.kdict and pitch_accents.kpitch built. Needs Inno Setup 6 or newer (scoop install
# extras/inno-setup).
#
#   powershell -ExecutionPolicy Bypass -File installer\make_installer.ps1
#
# Puts what the .exe loads next to it: onnxruntime.dll if the build uses
# it, with the Visual C++ runtime that onnxruntime.dll needs (Windows
# doesn't always have it), and for a GPU build the Vulkan loader, which the
# installer only installs where Windows has none. Then checks every DLL
# those files import is either installed with them or part of Windows.
param(
    [string]$BuildDir = "$PSScriptRoot\..\build-dist",
    # Where msvcp140.dll and the rest are copied from: Microsoft lets
    # programs ship them next to the .exe
    [string]$VcRuntimeDir = "$env:SystemRoot\System32"
)
$ErrorActionPreference = 'Stop'
$BuildDir = (Resolve-Path $BuildDir).Path

function Read-Cache([string]$name){
    $line = Select-String -Path "$BuildDir\CMakeCache.txt" -Pattern "^$name(:[A-Z]+)?=" | Select-Object -First 1
    if ($line){ return $line.Line -replace '^[^=]*=', '' }
    return ''
}

function Copy-Required([string]$path, [string]$to){
    if (-not (Test-Path $path)){ throw "Missing $path" }
    Copy-Item $path $to
}

foreach ($file in 'kodama.exe', 'jitendex.kdict', 'pitch_accents.kpitch'){
    if (-not (Test-Path "$BuildDir\$file")){
        throw "No $file in ${BuildDir}: build it first with: cmake --build $BuildDir -j --target kodama dictionary"
    }
}

$stage = "$BuildDir\installer"
$files = "$stage\files"
$fallback = "$stage\fallback"
if (Test-Path $stage){ Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force $files, $fallback, "$files\licenses" | Out-Null

Copy-Required "$BuildDir\kodama.exe" $files
Copy-Required "$BuildDir\jitendex.kdict" $files
Copy-Required "$BuildDir\pitch_accents.kpitch" $files
# Kodama's own licence and its third-party notices, from the source rather
# than the build, so they're always the current ones
Copy-Required "$PSScriptRoot\..\LICENSE" "$files\LICENSE.txt"
Copy-Required "$PSScriptRoot\..\THIRD-PARTY-NOTICES.txt" $files
Copy-Required "$PSScriptRoot\..\resources\fonts\OFL.txt" "$files\licenses\IBMPlexSansJP-OFL.txt"

$onnxruntime = Read-Cache 'ONNXRUNTIME_DLL'
if ($onnxruntime -and $onnxruntime -notlike '*NOTFOUND'){
    $package = Split-Path (Split-Path $onnxruntime)
    Copy-Required "$BuildDir\onnxruntime.dll" $files
    Copy-Required "$package\LICENSE" "$files\licenses\onnxruntime-LICENSE.txt"
    Copy-Required "$package\ThirdPartyNotices.txt" "$files\licenses\onnxruntime-ThirdPartyNotices.txt"
    foreach ($dll in 'msvcp140.dll', 'msvcp140_1.dll', 'vcruntime140.dll', 'vcruntime140_1.dll'){
        Copy-Required "$VcRuntimeDir\$dll" $files
    }
}

if ((Read-Cache 'GGML_VULKAN') -eq 'ON'){
    # The loader the build linked against: its import library is in lib,
    # the DLL in bin
    $library = Read-Cache 'Vulkan_LIBRARY'
    $prefix = Split-Path (Split-Path $library)
    Copy-Required "$prefix\bin\vulkan-1.dll" $fallback
    Copy-Required "$prefix\share\licenses\vulkan-loader\LICENSE" "$files\licenses\vulkan-loader-LICENSE.txt"
}

# Every DLL imported by what's installed: shipped, or part of Windows. The
# Visual C++ runtime and the Vulkan loader are in this PC's System32 but
# not on every PC's, so they count only when shipped.
$objdump = Read-Cache 'CMAKE_OBJDUMP'
if (-not $objdump -or -not (Test-Path $objdump)){ $objdump = (Get-Command objdump).Source }
$shipped = @(Get-ChildItem $files, $fallback -Filter *.dll | ForEach-Object { $_.Name.ToLower() })
$missing = @()
foreach ($binary in Get-ChildItem $files, $fallback -Include *.exe, *.dll -Recurse){
    $imports = & $objdump -p $binary.FullName | Select-String 'DLL Name: (.+)' |
        ForEach-Object { $_.Matches[0].Groups[1].Value.Trim().ToLower() }
    foreach ($dll in $imports){
        if ($shipped -contains $dll){ continue }
        $notWindows = $dll -match '^(msvcp|vcruntime|concrt|vulkan-1)'
        $inWindows = $dll -like 'api-ms-win-*' -or (Test-Path "$env:SystemRoot\System32\$dll")
        if ($notWindows -or -not $inWindows){ $missing += "$($binary.Name) needs $dll" }
    }
}
if ($missing){ throw "Not shipped and not part of Windows:`n$($missing -join "`n")" }

$version = (git -C $PSScriptRoot describe --tags) -replace '^v', ''
if (-not $version){ $version = Get-Date -Format 'yyyy.MM.dd' }

$iscc = Get-Command iscc -ErrorAction SilentlyContinue
$iscc = if ($iscc){ $iscc.Source } else {
    @("${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe", "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
      "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
}
if (-not $iscc){ throw 'Inno Setup not found: scoop install extras/inno-setup' }

$defines = @("/DAppVersion=$version", "/DFilesDir=$files", "/DFallbackDir=$fallback", "/DOutputDir=$BuildDir")
if (Get-ChildItem $fallback){ $defines += '/DHasFallback' }
& $iscc /Q @defines "$PSScriptRoot\kodama.iss"
if ($LASTEXITCODE -ne 0){ throw "ISCC failed ($LASTEXITCODE)" }
Write-Host "Made $BuildDir\Kodama-Setup-$version.exe"
