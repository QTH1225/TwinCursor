param(
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$buildDir = Join-Path $root "build"
if (-not (Test-Path $buildDir)) {
    New-Item -ItemType Directory -Path $buildDir | Out-Null
}

$gpp = Get-Command g++ -ErrorAction Stop | Select-Object -ExpandProperty Source
$windres = Get-Command windres -ErrorAction Stop | Select-Object -ExpandProperty Source

Write-Host "[1/3] Compiling resources..." -ForegroundColor Cyan
$resObj = Join-Path $buildDir "resource.o"
& $windres -I (Join-Path $root "src") (Join-Path $root "src\resource.rc") -o $resObj
if ($LASTEXITCODE -ne 0) { throw "windres failed ($LASTEXITCODE)" }

Write-Host "[2/3] Building TwinCursor.exe..." -ForegroundColor Cyan
$exePath = Join-Path $buildDir "TwinCursor.exe"
$sources = @(
    "src\core_logic.cpp",
    "src\config_store.cpp",
    "src\device_info.cpp",
    "src\cursor_renderer.cpp",
    "src\cursor_overlay.cpp",
    "src\system_cursor.cpp",
    "src\input_thread.cpp",
    "src\ui_window.cpp",
    "src\main.cpp"
) | ForEach-Object { Join-Path $root $_ }

& $gpp -std=c++20 -O2 -Wall -Wextra -municode -mwindows -static-libgcc -static-libstdc++ `
    -I (Join-Path $root "src") `
    $sources $resObj `
    -o $exePath `
    -lgdiplus -lole32 -lsetupapi -lcomctl32 -lshell32 -luser32 -lgdi32 -ldwmapi
if ($LASTEXITCODE -ne 0) { throw "g++ build failed ($LASTEXITCODE)" }

$sizeKB = [Math]::Round((Get-Item $exePath).Length / 1024, 1)
Write-Host "Built: $exePath ($sizeKB KB)" -ForegroundColor Green

if (-not $SkipTests) {
    Write-Host "[3/3] Building and running unit tests..." -ForegroundColor Cyan
    $testExe = Join-Path $buildDir "test_core.exe"
    & $gpp -std=c++20 -O2 -Wall -Wextra -static-libgcc -static-libstdc++ `
        -I (Join-Path $root "src") `
        (Join-Path $root "src\core_logic.cpp") `
        (Join-Path $root "src\config_store.cpp") `
        (Join-Path $root "tests\test_core.cpp") `
        -o $testExe -luser32 -lshell32
    if ($LASTEXITCODE -ne 0) { throw "test build failed ($LASTEXITCODE)" }

    & $testExe
    if ($LASTEXITCODE -ne 0) { throw "unit tests failed ($LASTEXITCODE)" }
}
