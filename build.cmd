@echo off
rem Builds build\vise-discord.asi with MSVC, without CMake.
rem Needs Visual Studio 2022 (any edition) with "Desktop development with C++".
setlocal
cd /d "%~dp0"

where cl >nul 2>nul
if not errorlevel 1 goto build

set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VCVARS=%%i\VC\Auxiliary\Build\vcvars64.bat"
)
if not defined VCVARS for %%e in (Community Professional Enterprise BuildTools) do (
    if exist "%ProgramFiles%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat"
)
if not defined VCVARS (
    echo Visual Studio 2022 with C++ tools not found.
    exit /b 1
)
call "%VCVARS%" >nul

:build

if not exist build mkdir build
cl /nologo /std:c++20 /O2 /MT /EHsc /W4 /permissive- /utf-8 /LD ^
   /I third_party\vise-sdk\include ^
   src\plugin.cpp src\config.cpp src\discord_ipc.cpp ^
   /Fo"build\\" /Fe"build\vise-discord.asi" ^
   /link user32.lib /NOLOGO
if errorlevel 1 exit /b 1

copy /y config\vise-discord.ini build\ >nul
copy /y config\vise-discord-missions.ini build\ >nul
copy /y config\vise-discord-story.txt build\ >nul
copy /y config\vise-discord-places.ini build\ >nul
echo.
echo Done: build\vise-discord.asi  (copy it and the vise-discord-* files from build\ into your runner's plugins\ folder)
