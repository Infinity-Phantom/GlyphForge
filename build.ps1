<#
.SYNOPSIS
  Builds GlyphForge (and optionally tests, distribution and installer)
  with g++ and C++23.

.EXAMPLE
  .\build.ps1
  .\build.ps1 -Tests
  .\build.ps1 -Package
  .\build.ps1 -Clean -Tests
#>
param(
    [switch]$Tests,
    [switch]$Clean,
    [switch]$Run,
    [switch]$Package,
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
        "-Wno-missing-field-initializers",
        "-Isrc"
    )
    $excluded = @(
        (Join-Path $root "src\setup.cpp"),
        (Join-Path $root "src\uninstall.cpp")
    )
    $engineSources = Get-ChildItem -Path "$root\src" -Recurse -Filter *.cpp |
        Where-Object { $excluded -notcontains $_.FullName } |
        ForEach-Object { $_.FullName }
    $linkArgs = @()
    $staticArgs = @()
    if ($env:OS -eq "Windows_NT") {
        $linkArgs += "-lwinmm"
        # Distributed binaries must not depend on MinGW runtime DLLs.
        $staticArgs = @("-static", "-static-libgcc", "-static-libstdc++")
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
        return
    }

    # Engine resources (icon + VERSIONINFO) on Windows.
    $resources = @()
    $windres = Get-Command windres -ErrorAction SilentlyContinue
    if ($windres) {
        $rcOutput = Join-Path $root "build\glyphforge_res.o"
        & $windres.Source -I"$root\assets" "$root\src\resources\glyphforge.rc" -O coff -o $rcOutput
        if ($LASTEXITCODE -ne 0) {
            throw "windres failed for glyphforge.rc"
        }
        $resources += $rcOutput
    }

    $output = Join-Path $root "build\glyphforge.exe"
    Write-Host "g++: building engine -> $output"
    & $Compiler @flags @staticArgs @engineSources @resources -o $output @linkArgs
    if ($LASTEXITCODE -ne 0) {
        throw "engine build failed with exit code $LASTEXITCODE"
    }
    Write-Host "Built $output"

    if ($Package) {
        if (-not $windres) {
            throw "packaging requires windres (MinGW binutils)"
        }
        # Setup stub (self-extracting GUI installer, payload appended later).
        $setupSources = @(
            (Join-Path $root "src\setup.cpp"),
            (Join-Path $root "src\game\installer.cpp"),
            (Join-Path $root "src\core\zip_writer.cpp"),
            (Join-Path $root "src\core\zip.cpp"),
            (Join-Path $root "src\core\inflate.cpp")
        )
        $setupRes = Join-Path $root "build\setup_res.o"
        & $windres.Source -I"$root\assets" "$root\src\resources\setup.rc" -O coff -o $setupRes
        if ($LASTEXITCODE -ne 0) {
            throw "windres failed for setup.rc"
        }
        $setupStub = Join-Path $root "build\GlyphForgeSetupStub.exe"
        Write-Host "g++: building setup stub -> $setupStub"
        & $Compiler @flags @staticArgs -mwindows @setupSources $setupRes -o $setupStub `
            -lole32 -luuid -lshell32
        if ($LASTEXITCODE -ne 0) {
            throw "setup stub build failed with exit code $LASTEXITCODE"
        }

        # Uninstaller.
        $uninstallRes = Join-Path $root "build\uninstall_res.o"
        & $windres.Source -I"$root\assets" "$root\src\resources\uninstall.rc" -O coff -o $uninstallRes
        if ($LASTEXITCODE -ne 0) {
            throw "windres failed for uninstall.rc"
        }
        $uninstaller = Join-Path $root "build\GlyphForgeUninstall.exe"
        Write-Host "g++: building uninstaller -> $uninstaller"
        & $Compiler @flags @staticArgs -mwindows "$root\src\uninstall.cpp" $uninstallRes `
            -o $uninstaller -lole32 -luuid -lshell32
        if ($LASTEXITCODE -ne 0) {
            throw "uninstaller build failed with exit code $LASTEXITCODE"
        }

        # Distribution directory: a normal multi-file application after install.
        $dist = Join-Path $root "build\dist"
        Remove-Item -Recurse -Force $dist -ErrorAction SilentlyContinue
        New-Item -ItemType Directory -Force -Path $dist | Out-Null
        Copy-Item $output (Join-Path $dist "glyphforge.exe")
        Copy-Item $uninstaller (Join-Path $dist "GlyphForgeUninstall.exe")
        foreach ($directory in @("lang", "docs")) {
            $source = Join-Path $root $directory
            if (Test-Path $source) {
                Copy-Item $source (Join-Path $dist $directory) -Recurse
            }
            else {
                Write-Warning "distribution: missing $directory/"
            }
        }
        # Only packaged scenarios and their README are installed, never sources.
        $gamesDir = Join-Path $dist "games"
        New-Item -ItemType Directory -Force -Path $gamesDir | Out-Null
        Get-ChildItem (Join-Path $root "games") -File |
            Where-Object { $_.Extension -eq ".zip" -or $_.Extension -eq ".md" } |
            Copy-Item -Destination $gamesDir
        foreach ($file in @("README.md", "README.zh-CN.md", "CHANGELOG.md", "CHANGELOG.zh-CN.md", "LICENSE")) {
            $source = Join-Path $root $file
            if (Test-Path $source) {
                Copy-Item $source $dist
            }
        }

        $version = "1.1.1"
        $versionMatch = Select-String -Path (Join-Path $root "src\version.hpp") -Pattern 'kVersion = "([^"]+)"'
        if ($versionMatch) { $version = $versionMatch.Matches[0].Groups[1].Value }
        $installer = Join-Path $root "build\GlyphForge-$version-Setup.exe"
        Write-Host "packaging: building installer -> $installer"
        & $output --build-installer --dist $dist --stub $setupStub --output $installer
        if ($LASTEXITCODE -ne 0) {
            throw "installer build failed with exit code $LASTEXITCODE"
        }
        Write-Host "Built installer $installer"
    }

    if ($Run) {
        & $output
    }
}
finally {
    Pop-Location
}
