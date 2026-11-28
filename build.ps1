#!/usr/bin/env pwsh
# Build GlyphForge with a C++23 compiler. No third-party dependencies.
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root

$cxx = $env:CXX
if (-not $cxx) {
    $found = Get-Command g++ -ErrorAction SilentlyContinue
    if (-not $found) {
        $found = Get-Command clang++ -ErrorAction SilentlyContinue
    }
    if (-not $found) {
        Write-Error "g++ or clang++ was not found. Install a C++23 capable compiler first."
        exit 1
    }
    $cxx = $found.Source
}

$engineSources = Get-ChildItem "src/engine/*.cpp" | ForEach-Object { $_.FullName }
$commonFlags = @("-std=c++23", "-O2", "-Wall", "-Wextra", "-Wpedantic",
                 "-Isrc", "-Isrc/engine")
New-Item -ItemType Directory -Force build | Out-Null

Write-Host "==> Building build/glyphforge.exe with $cxx"
& $cxx @commonFlags -o "build/glyphforge.exe" "src/main.cpp" @engineSources
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "==> Building build/gf_tests.exe"
& $cxx @commonFlags -g -o "build/gf_tests.exe" "tests/test_engine.cpp" @engineSources
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "==> Validating demo content"
& "build/glyphforge.exe" --validate --game games/demo
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "==> Running tests"
& "build/gf_tests.exe"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host ""
Write-Host "Build complete: build/glyphforge.exe"
Write-Host "Run: .\build\glyphforge.exe"
