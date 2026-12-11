@echo off
setlocal
if exist "%~dp0build\bin\Fieldglass.exe" goto play
call "%~dp0Build.cmd" || (pause & exit /b 1)
:play
start "Fieldglass" /D "%~dp0build\bin" "%~dp0build\bin\Fieldglass.exe"
