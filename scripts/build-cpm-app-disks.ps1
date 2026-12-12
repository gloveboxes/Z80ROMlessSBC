#!/usr/bin/env pwsh

[CmdletBinding()]
param(
    [switch] $AssemblyOnly,
    [string] $DccDirectory,
    [string] $Dccmake = 'dccmake',
    [string] $LibraryLinker = $env:DCC_L80CC,
    [string] $Ntvcm = 'ntvcm',
    [string] $DiskA,
    [string] $DiskB,
    [string] $DiskC,
    [string] $DiskD,
    [string] $Python = $(if ($IsWindows) { 'python' } else { 'python3' }),
    [switch] $ListOnly
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$repoRoot = Split-Path $PSScriptRoot -Parent
$sourceRoot = Join-Path $repoRoot 'Apps'
$sharedBuild = Join-Path $sourceRoot 'build-all.ps1'
$native = Join-Path $repoRoot 'src/disks/native'
$images = [ordered]@{
    A = $(if ($DiskA) { $DiskA } else { Join-Path $native 'drive_a_cpm63k.img' })
    B = $(if ($DiskB) { $DiskB } else { Join-Path $native 'drive_b_bdsc.img' })
    C = $(if ($DiskC) { $DiskC } else { Join-Path $native 'drive_c_escape.img' })
    D = $(if ($DiskD) { $DiskD } else { Join-Path $native 'drive_d_blank.img' })
}
if (-not (Test-Path -LiteralPath $sharedBuild -PathType Leaf)) {
    throw 'Initialize the Apps submodule: git submodule update --init Apps'
}

if ($ListOnly) {
    & $sharedBuild -ListOnly -AssemblyOnly:$AssemblyOnly
    return
}

# Resolve image overrides against the caller's working directory.
foreach ($drive in @($images.Keys)) {
    $path = Get-Item -LiteralPath $images[$drive]
    if ($path.PSIsContainer -or $path.Length -ne 524288) {
        throw "Expected a 512 KiB disk image for drive ${drive}: $path"
    }
    $images[$drive] = $path.FullName
}
if (@($images.Values | Select-Object -Unique).Count -ne $images.Count) {
    throw 'Drives A-D must use distinct disk images'
}
$Python = (Get-Command $Python -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
if (-not $DccDirectory) { $DccDirectory = $env:DCC_DIR }
if ($DccDirectory) {
    $DccDirectory = (Resolve-Path -LiteralPath $DccDirectory).Path
    if ($Dccmake -eq 'dccmake') {
        $Dccmake = Join-Path $DccDirectory $(if ($IsWindows) { 'dccmake.exe' } else { 'dccmake' })
    }
}
$Dccmake = (Get-Command $Dccmake -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
if (-not $DccDirectory) { $DccDirectory = Split-Path $Dccmake -Parent }
if ($Ntvcm -eq 'ntvcm' -and $env:NTVCM_DIR) {
    $Ntvcm = Join-Path $env:NTVCM_DIR $(if ($IsWindows) { 'ntvcm.exe' } else { 'ntvcm' })
}
$Ntvcm = (Get-Command $Ntvcm -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
if ($LibraryLinker -and -not $AssemblyOnly) {
    $LibraryLinker = (Get-Command $LibraryLinker -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
}

$buildRoot = Join-Path $repoRoot 'build'
$null = New-Item -ItemType Directory -Path $buildRoot -Force
$workspace = Join-Path $buildRoot "cpm-apps-$([guid]::NewGuid().ToString('N'))"
$appsRoot = Join-Path $workspace 'Apps'
$hooks = Join-Path $workspace 'scripts'
$stagedDisks = Join-Path $workspace 'disks'
$null = New-Item -ItemType Directory -Path $workspace
$previousNtvcmDirectory = $env:NTVCM_DIR
try {
    $env:NTVCM_DIR = Split-Path $Ntvcm -Parent
    $null = New-Item -ItemType Directory -Path $appsRoot, $hooks, $stagedDisks

    # Build from a copy so generators cannot replace sources in the submodule.
    Get-ChildItem -LiteralPath $sourceRoot -Force |
        Where-Object Name -ne '.git' |
        Copy-Item -Destination $appsRoot -Recurse -Force
    foreach ($helper in @('build-dcc-app.ps1', 'build-asm-app.ps1', 'cpm-install-native.py')) {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot $helper) -Destination $hooks
    }

    # The install hook collects each built file for one validated disk update.
    $files = Join-Path $workspace 'files'
    $buildOptions = @{
        AssemblyOnly = $AssemblyOnly
        DccDirectory = $DccDirectory
        Dccmake = $Dccmake
        LibraryLinker = $LibraryLinker
        Ntvcm = $Ntvcm
        Python = $Python
        DiskFormat = 'Native'
    }
    foreach ($drive in $images.Keys) {
        $null = New-Item -ItemType Directory -Path (Join-Path $files $drive)
        $path = Join-Path $stagedDisks "$drive.img"
        Copy-Item -LiteralPath $images[$drive] -Destination $path
        $buildOptions["Disk$drive"] = $path
    }
    & (Join-Path $appsRoot 'build-all.ps1') @buildOptions

    $diskPaths = @($images.Values)
    & $Python (Join-Path $PSScriptRoot 'install-cpm-apps.py') $workspace @diskPaths
    if ($LASTEXITCODE -ne 0) { throw "Disk installation failed with exit code $LASTEXITCODE" }
    Write-Host 'CP/M application disks ready'
}
finally {
    $env:NTVCM_DIR = $previousNtvcmDirectory
    Remove-Item -LiteralPath $workspace -Recurse -Force
}
