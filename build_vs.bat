@echo off
setlocal ENABLEDELAYEDEXPANSION

:: Wrapper that locates Visual Studio build environment and then runs build.bat
:: Usage: build_vs.bat [debug|release]

set CONFIG=%1
if "%CONFIG%"=="" set CONFIG=release

set VSWHERE="%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set VSCMD=""

if exist %VSWHERE% (
  for /f "usebackq tokens=*" %%i in (`%VSWHERE% -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    set VSROOT=%%i
  )
  if defined VSROOT (
    if exist "%VSROOT%\Common7\Tools\VsDevCmd.bat" set VSCMD="%VSROOT%\Common7\Tools\VsDevCmd.bat"
  )
)

:: Fallback common locations (VS 2022)
if %VSCMD%=="" (
  if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" set VSCMD="%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat"
)
if %VSCMD%=="" (
  if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Professional\Common7\Tools\VsDevCmd.bat" set VSCMD="%ProgramFiles%\Microsoft Visual Studio\2022\Professional\Common7\Tools\VsDevCmd.bat"
)
if %VSCMD%=="" (
  if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\Common7\Tools\VsDevCmd.bat" set VSCMD="%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\Common7\Tools\VsDevCmd.bat"
)

if %VSCMD%=="" (
  echo Could not locate Visual Studio Developer Command environment. Please open "x64 Native Tools Command Prompt for VS" and run build.bat directly.
  exit /b 1
)

call %VSCMD% -arch=x64 >nul
call "%~dp0build.bat" %CONFIG%
exit /b %ERRORLEVEL%
