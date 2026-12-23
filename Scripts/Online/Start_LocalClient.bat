@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not exist "ArtisticSW2026.exe" (
    echo Keep this file in the Windows game folder.
    pause
    exit /b 1
)
start "" "ArtisticSW2026.exe" -Exhibition -LocalClient -NoSteam
popd
exit /b 0
