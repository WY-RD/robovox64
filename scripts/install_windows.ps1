param(
    [switch]$PerUser
)

$ErrorActionPreference = "Stop"

# ==============================================================================
# ROBOVOX-64 Windows Installer
#   Installs VST3, Standalone EXE, CLI, presets, and Song Profiler assets
#   relative to the extracted package directory ($PSScriptRoot).
# ==============================================================================

$PackageRoot = $PSScriptRoot
$Vst3Src = Join-Path $PackageRoot "ROBOVOX-64.vst3"
$AppSrc = Join-Path $PackageRoot "ROBOVOX-64.exe"
$CliSrc = Join-Path $PackageRoot "robovox_cli.exe"
$VstPresetSrc = Join-Path $PackageRoot "presets\vst3"
$ProfileSrc = Join-Path $PackageRoot "presets\profiles"
$AuditionSrc = Join-Path $PackageRoot "presets\audition"
$ProfilerToolsSrc = Join-Path $PackageRoot "profiler\tools\robovox_profiler"
$ProfilerReqSrc = Join-Path $PackageRoot "profiler\requirements.txt"

function Test-DirectoryWritable {
    param([string]$Path)
    try {
        if (-not (Test-Path $Path)) {
            New-Item -ItemType Directory -Path $Path -Force | Out-Null
        }
        $probe = Join-Path $Path (".robovox_write_test_" + [System.Guid]::NewGuid().ToString("N"))
        New-Item -ItemType File -Path $probe -Force | Out-Null
        [System.IO.File]::Delete($probe)
        return $true
    } catch {
        return $false
    }
}

Write-Host "--------------------------------------------------"
Write-Host "  ROBOVOX-64 Windows Installer"
Write-Host "  Jarvis Lab - Voice-Input Robot Vocoder"
Write-Host "--------------------------------------------------"

# [1/4] VST3 plugin
$SystemVst3Root = Join-Path $env:ProgramFiles "Common Files\VST3"
$UserVst3Root = Join-Path $env:LOCALAPPDATA "Programs\Common\VST3"
if (-not $PerUser -and (Test-DirectoryWritable $SystemVst3Root)) {
    $Vst3Root = $SystemVst3Root
} else {
    $Vst3Root = $UserVst3Root
    New-Item -ItemType Directory -Path $Vst3Root -Force | Out-Null
}
$Vst3Dst = Join-Path $Vst3Root "ROBOVOX-64.vst3"
if (Test-Path $Vst3Src) {
    Write-Host "[1/4] Installing VST3 plugin to $Vst3Dst ..."
    Copy-Item -Path $Vst3Src -Destination $Vst3Root -Recurse -Force
} else {
    throw "Missing VST3 bundle at $Vst3Src"
}

# [2/4] Standalone & CLI
$BinDst = Join-Path $env:LOCALAPPDATA "Programs\ROBOVOX-64"
New-Item -ItemType Directory -Path $BinDst -Force | Out-Null
Write-Host "[2/4] Installing Standalone App and CLI to $BinDst ..."
if (Test-Path $AppSrc) {
    Copy-Item -Path $AppSrc -Destination (Join-Path $BinDst "ROBOVOX-64.exe") -Force
}
if (Test-Path $CliSrc) {
    Copy-Item -Path $CliSrc -Destination (Join-Path $BinDst "robovox_cli.exe") -Force
}

# [3/4] Presets & Audition Assets
$RobovoxAppData = Join-Path $env:APPDATA "Jarvis Lab\ROBOVOX-64"
$FactoryDst = Join-Path $RobovoxAppData "Presets\Factory"
$UserPresetsDst = Join-Path $RobovoxAppData "Presets\User"
$PresetsAuditionDst = Join-Path $RobovoxAppData "Presets\audition"
New-Item -ItemType Directory -Path $FactoryDst, $UserPresetsDst, $PresetsAuditionDst -Force | Out-Null

Write-Host "[3/4] Installing Factory VST3 Presets & User Profiles..."
if (Test-Path $VstPresetSrc) {
    Get-ChildItem -Path $VstPresetSrc -Filter "*.vstpreset" | ForEach-Object {
        Copy-Item -Path $_.FullName -Destination $FactoryDst -Force
    }
}
if (Test-Path $ProfileSrc) {
    Get-ChildItem -Path $ProfileSrc -Filter "*.rvxprofile.json" | ForEach-Object {
        Copy-Item -Path $_.FullName -Destination $UserPresetsDst -Force
    }
}
if (Test-Path $AuditionSrc) {
    Get-ChildItem -Path $AuditionSrc -Filter "*.wav" | ForEach-Object {
        Copy-Item -Path $_.FullName -Destination $PresetsAuditionDst -Force
    }
}

# [4/4] Song Profiler Worker & CLI
$ProfilerDst = Join-Path $RobovoxAppData "profiler"
$ProfilerToolsDst = Join-Path $ProfilerDst "tools\robovox_profiler"
$ProfilerAuditionDst = Join-Path $ProfilerDst "audition"
New-Item -ItemType Directory -Path $ProfilerToolsDst, $ProfilerAuditionDst -Force | Out-Null

Write-Host "[4/4] Installing Song Profiler worker to $ProfilerDst ..."
if (Test-Path $ProfilerToolsSrc) {
    Copy-Item -Path (Join-Path $ProfilerToolsSrc "*") -Destination $ProfilerToolsDst -Recurse -Force
}
if (Test-Path $ProfilerReqSrc) {
    Copy-Item -Path $ProfilerReqSrc -Destination (Join-Path $ProfilerDst "requirements.txt") -Force
}
if (Test-Path $CliSrc) {
    Copy-Item -Path $CliSrc -Destination (Join-Path $ProfilerDst "robovox_cli.exe") -Force
}
if (Test-Path $AuditionSrc) {
    Get-ChildItem -Path $AuditionSrc -Filter "*.wav" | ForEach-Object {
        Copy-Item -Path $_.FullName -Destination $ProfilerAuditionDst -Force
    }
}

Write-Host "--------------------------------------------------"
Write-Host "  SUCCESS: ROBOVOX-64 installed!"
Write-Host "--------------------------------------------------"
Write-Host "  - VST3:          $Vst3Dst"
Write-Host "  - Standalone:    $(Join-Path $BinDst 'ROBOVOX-64.exe')"
Write-Host "  - CLI:           $(Join-Path $BinDst 'robovox_cli.exe')"
Write-Host "  - User Profiles: $UserPresetsDst"
Write-Host "  - Profiler Dir:  $ProfilerDst"
Write-Host "--------------------------------------------------"
