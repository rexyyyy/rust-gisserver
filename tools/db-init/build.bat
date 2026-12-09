@echo off
chcp 65001 >nul
REM Build rgs-db-init with Qt 6.8.3 / MSVC2022 x64.
REM Output: build\rgs-db-init.exe + Qt runtime DLLs (windeployqt).
REM NOTE: run from cmd / PowerShell; do NOT use Git Bash (CRLF path issues).

set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
set "QT_PREFIX=D:\Qt6.8\6.8.3\msvc2022_64"

cd /d "%~dp0"

if exist "%VCVARS%" (
    echo [MSVC] %VCVARS%
    call "%VCVARS%"
) else (
    echo [ERROR] vcvars64.bat not found
    exit /b 1
)

if not exist "%QT_PREFIX%\bin\qmake.exe" (
    echo [ERROR] Qt kit not found: %QT_PREFIX%
    exit /b 1
)

echo [CMake] configure
cmake -S . -B build -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="%QT_PREFIX%"
if errorlevel 1 exit /b 1

echo [CMake] build
cmake --build build
if errorlevel 1 exit /b 1

echo [Qt] windeployqt
"%QT_PREFIX%\bin\windeployqt.exe" "build\rgs-db-init.exe"
if errorlevel 1 exit /b 1

echo.
echo [DONE] %CD%\build\rgs-db-init.exe
