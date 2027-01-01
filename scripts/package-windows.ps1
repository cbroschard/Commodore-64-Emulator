param(
    [switch]$Portable,
    [switch]$Zip,

    [ValidateSet("CodeBlocks", "CMake", "CMakeAuto")]
    [string]$BuildSystem = "CodeBlocks"
)

$ErrorActionPreference = "Stop"

# Resolve repository paths.
$Root = Split-Path -Parent $PSScriptRoot
# Select the build output directory.
switch ($BuildSystem) {
    "CodeBlocks" {
        $ReleaseDirectory = Join-Path $Root "bin\Release"
    }

    "CMake" {
        $ReleaseDirectory = Join-Path $Root "build\windows-release\bin"
    }

    "CMakeAuto" {
        $ReleaseDirectory = Join-Path $Root "build\windows-release-fetch\bin"
    }
}

if (!(Test-Path $ReleaseDirectory -PathType Container)) {
    throw "Build output directory not found: $ReleaseDirectory"
}
$DistributionDirectory = Join-Path $Root "distribution"
$OutputDirectory = Join-Path $Root "dist"

# Read the current emulator version.
$VersionHeader = Join-Path $Root "include\Version.h"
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
$PackageType = "Windows-x64"

if ($Portable) {
    $PackageType += "-Portable"
}

$PackageName = "Commodore-$Version-$PackageType"
$PackageDirectory = Join-Path $OutputDirectory $PackageName

Write-Host ""
Write-Host "Commodore 64 Emulator Packaging" -ForegroundColor Cyan
Write-Host "Version: $Version"
Write-Host "Package: $PackageName"
Write-Host "Build system: $BuildSystem"
Write-Host "Source directory: $ReleaseDirectory"
Write-Host ""

# Required runtime files.
$RequiredFiles = @(
    "Commodore.exe",
    "SDL3.dll",
    "SDL3_net.dll",
    "libgcc_s_seh-1.dll",
    "libstdc++-6.dll",
    "libwinpthread-1.dll"
)

# Validate all required files before packaging.
foreach ($File in $RequiredFiles) {
    $Source = Join-Path $ReleaseDirectory $File

    if (!(Test-Path $Source -PathType Leaf)) {
        throw "Required distribution file missing: $Source"
    }
}

$DefaultConfig = Join-Path $DistributionDirectory "commodore.cfg"

if (!(Test-Path $DefaultConfig -PathType Leaf)) {
    throw "Default distribution configuration not found."
}

# Refuse to overwrite an existing package.
if (Test-Path $PackageDirectory) {
    throw "Package directory already exists: $PackageDirectory"
}

New-Item -ItemType Directory -Force $PackageDirectory |
    Out-Null

# Copy executable and runtime dependencies.
foreach ($File in $RequiredFiles) {
    Write-Host "Copying $File"

    Copy-Item `
        (Join-Path $ReleaseDirectory $File) `
        $PackageDirectory
}

# Copy build information when available.
$BuildInfo = Join-Path $ReleaseDirectory "BUILD_INFO.txt"

if (Test-Path $BuildInfo -PathType Leaf) {
    Copy-Item $BuildInfo $PackageDirectory
}

# Copy clean default configuration.
Copy-Item $DefaultConfig $PackageDirectory

# Copy project documentation.
$DocumentationFiles = @(
    "README.md",
    "LICENSE",
    "LICENSE.txt"
)

foreach ($File in $DocumentationFiles) {
    $Source = Join-Path $Root $File

    if (Test-Path $Source -PathType Leaf) {
        Copy-Item $Source $PackageDirectory
    }
}

# Copy user documentation.
$DocsDirectory = Join-Path $Root "docs"

if (Test-Path $DocsDirectory -PathType Container) {
    Copy-Item `
        $DocsDirectory `
        $PackageDirectory `
        -Recurse
}

# Copy third-party licenses.
$LicenseDirectory = Join-Path $Root "licenses"

if (Test-Path $LicenseDirectory -PathType Container) {
    Copy-Item `
        $LicenseDirectory `
        $PackageDirectory `
        -Recurse
}

# Copy licenses from the actual compiled dependencies.
$GeneratedLicenseDirectory = Join-Path $ReleaseDirectory "licenses"

if (Test-Path $GeneratedLicenseDirectory -PathType Container) {
    $PackageLicenseDirectory = Join-Path $PackageDirectory "licenses"

    New-Item `
        -ItemType Directory `
        -Force `
        -Path $PackageLicenseDirectory |
        Out-Null

    Copy-Item `
        (Join-Path $GeneratedLicenseDirectory "*") `
        $PackageLicenseDirectory `
        -Recurse `
        -Force

    Write-Host "Copied generated dependency licenses."
}

# Enable portable mode when requested.
if ($Portable) {
    New-Item `
        -ItemType File `
        -Path (Join-Path $PackageDirectory "portable.flag") |
        Out-Null
}

# Calculate package size.
$TotalBytes = (
    Get-ChildItem $PackageDirectory -Recurse -File |
    Measure-Object -Property Length -Sum
).Sum

Write-Host ""
Write-Host "Packaging completed successfully." -ForegroundColor Green
Write-Host "Output: $PackageDirectory"
Write-Host ("Size: {0:N2} MiB" -f ($TotalBytes / 1MB))
Write-Host ""

# Generate ZIP archive when requested.
if ($Zip) {
    $ZipFile = Join-Path $OutputDirectory "$PackageName.zip"

    if (Test-Path $ZipFile) {
        throw "ZIP archive already exists: $ZipFile"
    }

    Write-Host "Creating ZIP archive..." -ForegroundColor Cyan

    Compress-Archive `
        -Path $PackageDirectory `
        -DestinationPath $ZipFile `
        -CompressionLevel Optimal

    if (!(Test-Path $ZipFile -PathType Leaf)) {
        throw "ZIP archive creation failed."
    }

    $ZipSize = (Get-Item $ZipFile).Length

    Write-Host ""
    Write-Host "ZIP archive created successfully." -ForegroundColor Green
    Write-Host "Output: $ZipFile"
    Write-Host ("Size: {0:N2} MiB" -f ($ZipSize / 1MB))
    Write-Host ("Compression savings: {0:N1}%" -f `
        ((1 - ($ZipSize / $TotalBytes)) * 100))
    Write-Host ""
}