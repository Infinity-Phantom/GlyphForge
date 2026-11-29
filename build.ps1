<#
.SYNOPSIS
  Builds GlyphForge (and optionally the test suite) with g++ and C++23.

.EXAMPLE
  .\build.ps1
  .\build.ps1 -Tests
  .\build.ps1 -Clean -Tests
#>
param(
    [switch]$Tests,
    [switch]$Clean,
    [switch]$Run,
    [string]$Compiler = "g++"
)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
Push-Location $root
try {
    if ($Clean) {
        Remove-Item -Recurse -Force "$root\build" -ErrorAction SilentlyContinue
    }
    New-Item -ItemType Directory -Force -Path "$root\build" | Out-Null

    $flags = @(
        "-std=c++23",
        "-O2",
        "-Wall",
        "-Wextra",
        "-Wno-unused-parameter",
        "-Isrc"
    )
    $engineSources = Get-ChildItem -Path "$root\src" -Recurse -Filter *.cpp |
        ForEach-Object { $_.FullName }
    $linkArgs = @()
    if ($env:OS -eq "Windows_NT") {
        $linkArgs += "-lwinmm"
    }

    if ($Tests) {
        $testSources = Get-ChildItem -Path "$root\tests" -Filter *.cpp |
            Where-Object { $_.Name -ne "main.cpp" } |
            ForEach-Object { $_.FullName }
        $librarySources = $engineSources |
            Where-Object { $_ -ne (Join-Path $root "src\main.cpp") }
        $testMain = Join-Path $root "tests\main.cpp"
        $output = Join-Path $root "build\glyphforge_tests.exe"
        Write-Host "g++: building tests -> $output"
        & $Compiler @flags @librarySources $testMain @testSources -o $output @linkArgs
        if ($LASTEXITCODE -ne 0) {
            throw "test build failed with exit code $LASTEXITCODE"
        }
        & $output
        if ($LASTEXITCODE -ne 0) {
            throw "tests failed with exit code $LASTEXITCODE"
        }
    }
    else {
        $output = Join-Path $root "build\glyphforge.exe"
        Write-Host "g++: building engine -> $output"
        & $Compiler @flags @engineSources -o $output @linkArgs
        if ($LASTEXITCODE -ne 0) {
            throw "engine build failed with exit code $LASTEXITCODE"
        }
        Write-Host "Built $output"
        if ($Run) {
            & $output
        }
    }
}
finally {
    Pop-Location
}
