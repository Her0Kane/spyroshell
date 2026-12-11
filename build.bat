@echo off
setlocal enabledelayedexpansion

echo ============================================================
echo   Building core_engine [DirectX 12 3D Font and Mesh Caster]
echo ============================================================

:: Locate vcvars64.bat using vswhere
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -find **\vcvars64.bat`) do (
    set "VCVARS=%%i"
)

if not defined VCVARS (
    echo [ERROR] Could not find vcvars64.bat for Visual Studio.
    exit /b 1
)

echo [INFO] Initializing MSVC environment: "%VCVARS%"
call "%VCVARS%" >nul 2>&1

if not exist "%~dp0build" mkdir "%~dp0build"
cd /d "%~dp0build"

echo [INFO] Compiling DirectX 12 3D Font Engine (C++17, /SUBSYSTEM:WINDOWS)...

cl.exe /nologo /O2 /W3 /EHsc /std:c++17 ^
    /I"%~dp0src" ^
    "%~dp0src\main.cpp" ^
    "%~dp0src\Font3D.cpp" ^
    "%~dp0src\Renderer3D.cpp" ^
    "%~dp0src\Terminal3D.cpp" ^
    "%~dp0src\AudioSystem.cpp" ^
    /Fe:"%~dp0core_engine.exe" ^
    /link /SUBSYSTEM:WINDOWS ^
    d3d12.lib dxgi.lib d3dcompiler.lib user32.lib gdi32.lib dwmapi.lib winmm.lib

if %ERRORLEVEL% equ 0 (
    echo.
    echo ============================================================
    echo   DIRECTX 12 3D FONT CASTING BUILD SUCCESSFUL!
    echo   Executable: "%~dp0core_engine.exe"
    echo ============================================================
) else (
    echo.
    echo [ERROR] DirectX 12 3D Font build failed with exit code %ERRORLEVEL%.
    exit /b %ERRORLEVEL%
)
