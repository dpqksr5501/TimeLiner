@echo off
setlocal DisableDelayedExpansion

if not defined SW_UE_SOURCE_ROOT set "SW_UE_SOURCE_ROOT=C:\UnrealSource\UE5.8.4"
if not defined SW_UE_LAUNCHER_ROOT set "SW_UE_LAUNCHER_ROOT=C:\Program Files\Epic Games\UE_5.8"
if not defined SW_SERVER_ARCHIVE_ROOT set "SW_SERVER_ARCHIVE_ROOT=C:\UnrealBuilds\ArtisticSW2026Server-UE58"
set "SourceEngine=%SW_UE_SOURCE_ROOT%"
set "LauncherEngine=%SW_UE_LAUNCHER_ROOT%"
set "ArchiveBase=%SW_SERVER_ARCHIVE_ROOT%"
set "Ubt=Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.exe"
for %%I in ("%~dp0..") do set "ProjectRoot=%%~fI"
set "ProjectFile=%ProjectRoot%\ArtisticSW2026.uproject"
set "Mode=%~1"
if not defined Mode set "Mode=package"
if /i "%Mode%"=="package" goto prerequisites
if /i "%Mode%"=="build" goto prerequisites
if /i "%Mode%"=="check" goto prerequisites
echo Usage: BuildServer.bat [package^|build^|check]
exit /b 2

:prerequisites
if not exist "%ProjectFile%" goto missing
if not exist "%SourceEngine%\%Ubt%" goto missing
if not exist "%SourceEngine%\Engine\Build\BatchFiles\RunUAT.bat" goto missing
if not exist "%LauncherEngine%\%Ubt%" goto missing
if exist "%SourceEngine%\Engine\Build\InstalledBuild.txt" goto wrongengine
call :validateengine "%SourceEngine%"
if errorlevel 1 goto wrongengine
call :validateengine "%LauncherEngine%"
if errorlevel 1 goto wrongengine
echo Project: %ProjectFile%
echo Source engine: %SourceEngine%
if /i "%Mode%"=="check" (
    echo Path and engine version checks passed. No build was run.
    exit /b 0
)

set "RunStamp="
for /f %%T in ('powershell.exe -NoProfile -Command "Get-Date -Format yyyyMMdd_HHmmss"') do set "RunStamp=%%T"
if not defined RunStamp (
    echo ERROR: Could not create the run timestamp.
    exit /b 1
)
set "LogDir=%ProjectRoot%\Saved\Logs\ServerBuilds\%RunStamp%_%RANDOM%"
mkdir "%LogDir%"
if errorlevel 1 exit /b 1
echo Close this project's Unreal Editor before building.
echo Logs: %LogDir%
if /i "%Mode%"=="build" goto buildonly

set "ArchiveDir=%ArchiveBase%\%RunStamp%_%RANDOM%"
echo Packaging Development Server. Please wait; output is written to package.log.
call "%SourceEngine%\Engine\Build\BatchFiles\RunUAT.bat" "-ScriptsForProject=%ProjectFile%" BuildCookRun "-project=%ProjectFile%" -noP4 -unattended -utf8output -server -noclient -serverplatform=Win64 -serverconfig=Development "-unrealexe=%SourceEngine%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -build -cook -stage -pak -iostore -package -archive "-archivedirectory=%ArchiveDir%" > "%LogDir%\package.log" 2>&1
set "PackageExit=%ERRORLEVEL%"
echo Restoring project Editor modules for the Launcher engine.
"%LauncherEngine%\%Ubt%" ArtisticSW2026Editor Win64 Development "-Project=%ProjectFile%" -WaitMutex -NoHotReloadFromIDE > "%LogDir%\launcher-editor.log" 2>&1
set "RestoreExit=%ERRORLEVEL%"
set "Result=%PackageExit%"
if not "%PackageExit%"=="0" (
    echo ERROR: Packaging failed with exit code %PackageExit%. See package.log.
) else (
    echo SUCCESS: Server package: %ArchiveDir%\WindowsServer
)
if not "%RestoreExit%"=="0" (
    echo ERROR: Launcher Editor rebuild failed with exit code %RestoreExit%. See launcher-editor.log.
    if "%PackageExit%"=="0" set "Result=%RestoreExit%"
)
goto finish

:buildonly
echo Compiling Development Server only. No Cook or package is produced.
"%SourceEngine%\%Ubt%" ArtisticSW2026Server Win64 Development "-Project=%ProjectFile%" -WaitMutex -NoHotReloadFromIDE > "%LogDir%\server-build.log" 2>&1
set "Result=%ERRORLEVEL%"
if "%Result%"=="0" (
    echo SUCCESS: Server compilation completed. This is not a distributable package.
) else (
    echo ERROR: Server compilation failed with exit code %Result%. See server-build.log.
)

:finish
echo Logs: %LogDir%
echo Final exit code: %Result%
pause
exit /b %Result%

:missing
echo ERROR: A project or engine build tool is missing.
echo Set SW_UE_SOURCE_ROOT to a built UE 5.8 source engine. See Scripts\SERVER_BUILD.md.
if /i "%Mode%"=="check" exit /b 1
pause
exit /b 1

:wrongengine
echo ERROR: Use matching UE 5.8 engines and a source build for the server.
if /i "%Mode%"=="check" exit /b 1
pause
exit /b 1

:validateengine
set "EngineToValidate=%~1"
powershell.exe -NoProfile -Command "$ErrorActionPreference = 'Stop'; $v = Get-Content -LiteralPath (Join-Path $env:EngineToValidate 'Engine/Build/Build.version') -Raw | ConvertFrom-Json; if ($v.MajorVersion -ne 5 -or $v.MinorVersion -ne 8) { exit 1 }"
exit /b %ERRORLEVEL%
