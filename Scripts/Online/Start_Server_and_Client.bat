@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
for %%I in ("..\..") do set "PROJECT_ROOT=%%~fI"
set "PROJECT=%PROJECT_ROOT%\ArtisticSW2026.uproject"
set "UE_ROOT=%ProgramFiles%\Epic Games\UE_5.8"
if defined SW_UE_LAUNCHER_ROOT set "UE_ROOT=%SW_UE_LAUNCHER_ROOT%"
set "UE=%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
if not exist "%PROJECT%" goto missing
if not exist "%UE%" goto missing
if not exist "Windows\Start_LocalClient.bat" goto missing
if not exist "Windows\ArtisticSW2026.exe" goto missing
powershell.exe -NoProfile -Command "if (Get-NetUDPEndpoint -LocalPort 7777 -ErrorAction SilentlyContinue) {exit 1}; exit 0"
if errorlevel 1 goto busy
set "RUN=%PROJECT_ROOT%\Saved\OnlineServer\%RANDOM%_%RANDOM%"
mkdir "%RUN%" || goto failed
set "SERVER_LOG=%RUN%\Server.log"
echo Starting the dedicated server on UDP 7777. Keep the new server window open.
echo Waiting for Lv_SampleBuild. The first launch may take several minutes.
echo %SERVER_LOG%
start "TimeLiner Dedicated Server - UDP 7777" "%UE%" "%PROJECT%" /Game/GameplayAbilitySystem/Lv_SampleBuild -server -SWExhibitionServer -port=7777 -NoSteam -NoSound -NullRHI -NoSplash -DisablePython -nop4 -unattended -stdout -FullStdOutLogOutput -abslog="%SERVER_LOG%" -UserDir="%RUN%\Profile"
for /l %%I in (1,1,300) do (
  if exist "%SERVER_LOG%" (
    findstr /L /C:"ExhibitionServer Ready Map=Lv_SampleBuild Port=7777" "%SERVER_LOG%" >nul && goto ready
    findstr /L /C:"Fatal error:" /C:"Engine exit requested" /C:"Failed to listen" "%SERVER_LOG%" >nul && goto failed
  )
  timeout /t 1 /nobreak >nul
)
goto failed
:ready
echo Dedicated server ready. Starting client 1.
call "Windows\Start_LocalClient.bat"
popd
exit /b 0
:busy
echo UDP 7777 is in use. If the server is already running, use Windows\Start_LocalClient.bat.
goto stop
:missing
echo Run this file from the online package under the project's Packaged folder on the development PC.
echo Check UE_5.8, ArtisticSW2026.uproject and the Windows folder.
goto stop
:failed
echo The server did not become ready. Check the server window and log before restarting.
:stop
pause
popd
exit /b 1
