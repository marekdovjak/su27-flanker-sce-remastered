@echo off
rem Builds Flanker.sln (Win32) from the command line, the same as Build in Visual Studio.
rem The launcher and the shim are then copied into game\.
rem Usage: build.cmd [Release|Debug] [Rebuild]
setlocal
set CONFIG=%~1
if "%CONFIG%"=="" set CONFIG=Release
set TARGET=%~2
if "%TARGET%"=="" set TARGET=Build

set VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe
set MSBUILD=
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -products * -requires Microsoft.Component.MSBuild Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find MSBuild\**\Bin\MSBuild.exe`) do set MSBUILD=%%i
if not defined MSBUILD (
  echo Visual Studio with MSBuild and the C++ x86/x64 tools was not found.
  exit /b 1
)

"%MSBUILD%" "%~dp0Flanker.sln" -nologo -m -v:minimal -t:%TARGET% -p:Configuration=%CONFIG% -p:Platform=x86
