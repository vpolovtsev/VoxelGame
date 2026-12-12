@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
set "ROOT=%CD%"
if not exist "%ROOT%\build\.tmp" mkdir "%ROOT%\build\.tmp"
set "TMP=%ROOT%\build\.tmp"
set "TEMP=%TMP%"
set "VSCMD_SKIP_SENDTELEMETRY=1"
set "DOTNET_CLI_TELEMETRY_OPTOUT=1"
set "NUGET_PACKAGES=%ROOT%\build\.packages"
set "DOTNET_CLI_HOME=%ROOT%\build\.dotnet"
if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" (
  where cl.exe >nul 2>nul && goto configured
)
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto notools
for /f "usebackq delims=" %%G in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%G"
if not defined VSPATH goto notools
call "%VSPATH%\Common7\Tools\VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64 || exit /b 1
:configured
cd /d "%ROOT%"
if /i "%~1"=="check" goto checks
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFIELD_HEADLESS_CHECKS=OFF || exit /b 1
cmake --build build --parallel || exit /b 1
echo Fieldglass ready: "%ROOT%\build\bin\Fieldglass.exe"
popd
exit /b 0
:checks
rem Only the CTest cases run without a rendered world. Reuse the same C++
rem objects and data; never substitute preview shaders into a player build.
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFIELD_HEADLESS_CHECKS=ON || exit /b 1
cmake --build build --parallel --target FieldglassCheck || exit /b 1
set "filter=%~2"
if not defined filter set "filter=."
set /a "workers=NUMBER_OF_PROCESSORS"
if defined CTEST_PARALLEL_LEVEL set /a "workers=CTEST_PARALLEL_LEVEL"
if %workers% LSS 1 set "workers=1"
if %workers% GTR 8 set "workers=8"
ctest --test-dir build --parallel %workers% --output-on-failure --no-tests=error -R "%filter%" || exit /b 1
popd
exit /b 0
:notools
echo Missing MSVC x64 tools or Windows SDK. Use an x64 VS developer prompt with CMake and Ninja on PATH.
exit /b 1
