param(
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$distDir = Join-Path $root "dist"
if (-not (Test-Path $distDir)) {
    New-Item -ItemType Directory -Path $distDir | Out-Null
}

# 1. Build TwinCursor.exe & run unit tests
Write-Host "=== Step 1: Build TwinCursor.exe ===" -ForegroundColor Cyan
if ($SkipTests) {
    & (Join-Path $root "build.ps1") -SkipTests
} else {
    & (Join-Path $root "build.ps1")
}
if ($LASTEXITCODE -ne 0) { throw "build.ps1 failed" }

# 2. Build Setup installer embedding TwinCursor.exe + LICENSE + logo
Write-Host "=== Step 2: Build TwinCursor-2.0.0-Setup.exe ===" -ForegroundColor Cyan
$gpp = Get-Command g++ -ErrorAction Stop | Select-Object -ExpandProperty Source
$windres = Get-Command windres -ErrorAction Stop | Select-Object -ExpandProperty Source

$setupResObj = Join-Path $root "build\setup_resource.o"
Push-Location (Join-Path $root "installer")
try {
    & $windres (Join-Path $root "installer\setup.rc") -o $setupResObj
    if ($LASTEXITCODE -ne 0) { throw "setup windres failed ($LASTEXITCODE)" }
} finally {
    Pop-Location
}

$setupExe = Join-Path $distDir "TwinCursor-2.0.0-Setup.exe"
& $gpp -std=c++20 -O2 -Wall -Wextra -municode -mwindows -static-libgcc -static-libstdc++ `
    (Join-Path $root "installer\setup.cpp") $setupResObj `
    -o $setupExe `
    -lgdiplus -lole32 -luuid -lcomctl32 -lshell32 -luser32 -lgdi32 -ldwmapi
if ($LASTEXITCODE -ne 0) { throw "setup g++ failed ($LASTEXITCODE)" }

# 3. Create portable ZIP package
Write-Host "=== Step 3: Create TwinCursor-2.0.0-windows.zip ===" -ForegroundColor Cyan
$zipStage = Join-Path $root "build\zip_stage"
if (Test-Path $zipStage) { Remove-Item $zipStage -Recurse -Force }
New-Item -ItemType Directory -Path $zipStage | Out-Null

Copy-Item (Join-Path $root "build\TwinCursor.exe") $zipStage
Copy-Item (Join-Path $root "LICENSE") $zipStage
Copy-Item (Join-Path $root "README.md") $zipStage
Copy-Item (Join-Path $root "README.en.md") $zipStage

$zipPath = Join-Path $distDir "TwinCursor-2.0.0-windows.zip"
if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($zipStage, $zipPath, [System.IO.Compression.CompressionLevel]::Optimal, $false)
Remove-Item $zipStage -Recurse -Force

$setupMB = [Math]::Round((Get-Item $setupExe).Length / 1MB, 2)
$zipMB = [Math]::Round((Get-Item $zipPath).Length / 1MB, 2)
Write-Host "Packaged:" -ForegroundColor Green
Write-Host "  $setupExe ($setupMB MB)" -ForegroundColor Green
Write-Host "  $zipPath ($zipMB MB)" -ForegroundColor Green
