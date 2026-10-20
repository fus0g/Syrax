@echo off
setlocal enabledelayedexpansion

echo ===================================================
echo   Building Syrax (C++20 + Qt6 Native Desktop App)
echo ===================================================

:: 1. Initialize MSVC Environment
if exist "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" (
    call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
) else (
    echo [ERROR] MSVC vcvars64.bat not found!
    exit /b 1
)

:: 2. Set Paths for Qt6 and Ninja
set "QT_DIR=C:\Qt\6.8.2\msvc2022_64"
set "PATH=%QT_DIR%\bin;C:\Program Files\CMake\bin;%PATH%"

echo Using Qt at: %QT_DIR%
cmake --version
ninja --version

:: 3. Configure with CMake
if not exist "build" mkdir build
cmake -B build -G Ninja ^
    -DCMAKE_PREFIX_PATH="%QT_DIR%" ^
    -DCMAKE_BUILD_TYPE=Release
if %ERRORLEVEL% neq 0 (
    echo [ERROR] CMake configuration failed!
    exit /b %ERRORLEVEL%
)

:: 4. Build with Ninja
cmake --build build --config Release
if %ERRORLEVEL% neq 0 (
    echo [ERROR] Build compilation failed!
    exit /b %ERRORLEVEL%
)

:: 5. Ensure bundled runtime assets are deployed into build/
if not exist "build\bin\tectonic.exe" (
    if not exist "build\bin" mkdir "build\bin"
    copy /y "bin\tectonic.exe" "build\bin\" >nul
)
if not exist "build\bundle\cache" (
    echo Copying pre-warmed offline TeX cache to build\bundle...
    xcopy /e /i /y "bundle\cache" "build\bundle\cache" >nul
)
:: 6. Sign binary with local Authenticode certificate (prevents Smart App Control blocks)
if exist "scripts\sign_binary.ps1" (
    powershell -NoProfile -ExecutionPolicy Bypass -File "scripts\sign_binary.ps1" -FilePath "build\Syrax.exe" >nul 2>&1
)

echo ===================================================
echo   Syrax Build Succeeded! Binary: build\Syrax.exe
echo ===================================================
