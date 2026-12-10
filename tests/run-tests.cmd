@echo off
rem Builds and runs the offline tests. The Discord pipe is redirected to a private test pipe.
setlocal
cd /d "%~dp0.."
where cl >nul 2>nul
if errorlevel 1 for %%e in (Community Professional Enterprise BuildTools) do (
    if exist "%ProgramFiles%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat" call "%ProgramFiles%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
)
if not exist build\tests mkdir build\tests
cl /nologo /std:c++20 /EHsc /W4 /permissive- /utf-8 /MT ^
   /DVISE_DISCORD_TEST_PIPE ^
   /I third_party\vise-sdk\include ^
   tests\tests.cpp src\config.cpp src\discord_ipc.cpp ^
   /Fo"build\tests\\" /Fe"build\tests\tests.exe"
if errorlevel 1 exit /b 1
build\tests\tests.exe
