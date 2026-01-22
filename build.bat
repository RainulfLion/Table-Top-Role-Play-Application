@echo off
setlocal ENABLEDELAYEDEXPANSION

:: Build TokenBoard (Win32 GDI) with MSVC cl
:: Usage: build.bat [debug|release]

set CONFIG=%1
if "%CONFIG%"=="" set CONFIG=release

set CFLAGS=/std:c++17 /W3 /EHsc /D_UNICODE /DUNICODE /nologo
set LFLAGS=/link user32.lib gdi32.lib Gdiplus.lib Comdlg32.lib

if /I "%CONFIG%"=="debug" (
  set CFLAGS=%CFLAGS% /Zi /Od /MDd
) else (
  set CFLAGS=%CFLAGS% /O2 /MD
)

if not exist main.cpp (
  echo main.cpp not found in %cd%
  exit /b 1
)

rem Build all sources (include fov.cpp for FOV/clip region code)
cl %CFLAGS% main.cpp ui_panel.cpp token_list.cpp location_list.cpp fov.cpp Save_Maps.cpp /Fe:TokenBoard.exe %LFLAGS%
if errorlevel 1 (
  echo Build failed.
  exit /b 1
)

echo.
echo Built TokenBoard.exe (%CONFIG%)
exit /b 0
