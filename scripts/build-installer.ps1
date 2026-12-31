$ErrorActionPreference = "Stop"

# Resolve repository paths.
$Root = Split-Path -Parent $PSScriptRoot
$VersionHeader = Join-Path $Root "include\Version.h"
$InstallerScript = Join-Path $Root "installer\Commodore64.iss"

# Read the emulator version.
$VersionContent = Get-Content $VersionHeader -Raw

$VersionParts = @()

foreach ($Component in @("MAJOR", "MINOR", "PATCH", "BUILD")) {
    $Pattern = "(?m)^\s*#define\s+COMMODORE_VERSION_$Component\s+(\d+)\s*$"

    if ($VersionContent -match $Pattern) {
        $VersionParts += $Matches[1]
    }
    else {
        throw "Unable to determine version component: $Component"
    }
}

if ($VersionContent -match '(?m)^\s*#define\s+COMMODORE_VERSION_SUFFIX\s+"([^"]*)"') {
    $VersionSuffix = $Matches[1]
}
else {
    throw "Unable to determine version suffix."
}

$Version = "v" + ($VersionParts -join ".") + $VersionSuffix

# Locate the Inno Setup compiler.
$CompilerCandidates = @(
    "${env:ProgramFiles}\Inno Setup 7\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 7\ISCC.exe",
    "${env:ProgramFiles}\Inno Setup 6\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:LOCALAPPDATA\Programs\Inno Setup 7\ISCC.exe",
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
)

$Compiler = $CompilerCandidates |
    Where-Object { Test-Path $_ -PathType Leaf } |
    Select-Object -First 1

if (!$Compiler) {
    $CompilerCommand = Get-Command ISCC.exe `
        -ErrorAction SilentlyContinue

    if ($CompilerCommand) {
        $Compiler = $CompilerCommand.Source
    }
}

if (!$Compiler) {
    throw "Inno Setup compiler not found."
}

# Locate the standard distribution package.
$PackageDirectory = Join-Path $Root `
    "dist\Commodore-$Version-Windows-x64"

if (!(Test-Path $PackageDirectory -PathType Container)) {
    throw "Distribution package not found. Run package-windows.ps1 first."
}

# Validate required package files.
$RequiredFiles = @(
    "Commodore.exe",
    "SDL3.dll",
    "SDL3_net.dll",
    "libgcc_s_seh-1.dll",
    "libstdc++-6.dll",
    "libwinpthread-1.dll",
    "commodore.cfg"
)

foreach ($File in $RequiredFiles) {
    if (!(Test-Path (Join-Path $PackageDirectory $File) -PathType Leaf)) {
        throw "Required package file missing: $File"
    }
}

# Prevent packaging a portable distribution.
if (Test-Path (Join-Path $PackageDirectory "portable.flag")) {
    throw "Cannot build an installer from a portable package."
}

# Verify the installer configuration.
if (!(Test-Path $InstallerScript -PathType Leaf)) {
    throw "Installer configuration not found."
}

$InstallerFile = Join-Path $Root `
    "dist\Commodore-$Version-Windows-x64-Setup.exe"

Write-Host ""
Write-Host "Commodore 64 Emulator Installer Build" -ForegroundColor Cyan
Write-Host "Version: $Version"
Write-Host "Compiler: $Compiler"
Write-Host "Package: $PackageDirectory"
Write-Host ""

# Compile the installer.
& $Compiler "/DMyAppVersion=$Version" $InstallerScript

if ($LASTEXITCODE -ne 0) {
    throw "Installer compilation failed."
}

# Verify generated installer.
if (!(Test-Path $InstallerFile -PathType Leaf)) {
    throw "Installer output not found."
}

$InstallerSize = (Get-Item $InstallerFile).Length

Write-Host ""
Write-Host "Installer created successfully." -ForegroundColor Green
Write-Host "Output: $InstallerFile"
Write-Host ("Size: {0:N2} MiB" -f ($InstallerSize / 1MB))
Write-Host ""