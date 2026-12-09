@echo off
rem Builds build\moveout_engine.exe and build\moveout_tests.exe with g++ (MSYS2 / MinGW-w64).
rem No CMake needed. Run from any directory: engine\build.bat
setlocal EnableExtensions EnableDelayedExpansion

set "ROOT=%~dp0.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"
set "ENGINE=%ROOT%\engine"
set "BUILD=%ROOT%\build"
set "OBJ=%BUILD%\obj"
set "FLAGS=-std=c++17 -O2 -Wall -Wextra -Wpedantic"

where g++ >nul 2>nul
if errorlevel 1 (
    echo ERROR: g++ was not found on PATH.
    echo Install MSYS2 from https://www.msys2.org, run: pacman -S mingw-w64-ucrt-x86_64-gcc
    echo then add C:\msys64\ucrt64\bin to PATH and open a new terminal.
    exit /b 1
)

if not exist "%OBJ%\core" mkdir "%OBJ%\core"
if not exist "%OBJ%\tests" mkdir "%OBJ%\tests"

echo [1/4] Compiling engine core...
set "CORE_OBJS="
for %%F in ("%ENGINE%\src\*.cpp") do (
    if /I not "%%~nF"=="main" (
        echo     %%~nxF
        g++ %FLAGS% -I"%ENGINE%\include" -isystem "%ENGINE%\third_party" -c "%%~fF" -o "%OBJ%\core\%%~nF.o"
        if errorlevel 1 goto :compile_failed
        set CORE_OBJS=!CORE_OBJS! "%OBJ%\core\%%~nF.o"
    )
)

echo [2/4] Linking moveout_engine.exe...
g++ %FLAGS% -I"%ENGINE%\include" -isystem "%ENGINE%\third_party" -c "%ENGINE%\src\main.cpp" -o "%OBJ%\main.o"
if errorlevel 1 goto :compile_failed
g++ -static -o "%BUILD%\moveout_engine.exe" "%OBJ%\main.o" !CORE_OBJS!
if errorlevel 1 goto :link_failed

echo [3/4] Compiling tests...
set "TEST_OBJS="
for %%F in ("%ENGINE%\tests\*.cpp") do (
    echo     %%~nxF
    g++ %FLAGS% -I"%ENGINE%\include" -I"%ENGINE%\tests" -isystem "%ENGINE%\third_party" -c "%%~fF" -o "%OBJ%\tests\%%~nF.o"
    if errorlevel 1 goto :compile_failed
    set TEST_OBJS=!TEST_OBJS! "%OBJ%\tests\%%~nF.o"
)

echo [4/4] Linking moveout_tests.exe...
g++ -static -o "%BUILD%\moveout_tests.exe" !TEST_OBJS! !CORE_OBJS!
if errorlevel 1 goto :link_failed

echo.
echo Build OK:
echo     %BUILD%\moveout_engine.exe
echo     %BUILD%\moveout_tests.exe
exit /b 0

:compile_failed
echo.
echo ERROR: compilation failed (see the messages above).
exit /b 1

:link_failed
echo.
echo ERROR: linking failed (see the messages above).
exit /b 1
