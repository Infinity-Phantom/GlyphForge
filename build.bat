@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build

set ENGINE=src\engine\utf8.cpp src\engine\json.cpp src\engine\canvas.cpp src\engine\terminal.cpp src\engine\content.cpp src\engine\game.cpp src\engine\game_ui.cpp

where g++ >nul 2>nul
if errorlevel 1 (
    echo g++ was not found. Install a C++23 capable compiler first.
    exit /b 1
)

echo ==^> Building build\glyphforge.exe
g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic -Isrc -Isrc\engine -o build\glyphforge.exe src\main.cpp %ENGINE%
if errorlevel 1 exit /b 1

echo ==^> Building build\gf_tests.exe
g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic -Isrc -Isrc\engine -g -o build\gf_tests.exe tests\test_engine.cpp %ENGINE%
if errorlevel 1 exit /b 1

echo ==^> Validating demo content
build\glyphforge.exe --validate --game games\demo
if errorlevel 1 exit /b 1

echo ==^> Running tests
build\gf_tests.exe
if errorlevel 1 exit /b 1

echo.
echo Build complete: build\glyphforge.exe
echo Run: build\glyphforge.exe
endlocal
