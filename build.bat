@echo off
rem Builds GlyphForge with g++ and C++23.
rem Usage: build.bat          build the engine
rem        build.bat tests    build and run the test suite
setlocal
if not exist build mkdir build

set CXX=g++
set FLAGS=-std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Isrc
set SOURCES=src\main.cpp src\app.cpp src\core\*.cpp src\game\*.cpp src\ui\*.cpp

if /I "%1"=="tests" goto tests

echo windres: building engine resources
windres -Iassets src\resources\glyphforge.rc -O coff -o build\glyphforge_res.o
if errorlevel 1 (
    echo Resource build failed.
    exit /b 1
)

echo g++: building engine -^> build\glyphforge.exe
%CXX% %FLAGS% %SOURCES% build\glyphforge_res.o -o build\glyphforge.exe -lwinmm
if errorlevel 1 (
    echo Build failed.
    exit /b 1
)
echo Built build\glyphforge.exe
exit /b 0

:tests
echo g++: building tests -^> build\glyphforge_tests.exe
%CXX% %FLAGS% src\core\*.cpp src\game\*.cpp src\ui\*.cpp tests\main.cpp tests\framework.cpp tests\test_*.cpp -o build\glyphforge_tests.exe -lwinmm
if errorlevel 1 (
    echo Test build failed.
    exit /b 1
)
build\glyphforge_tests.exe
exit /b %errorlevel%
