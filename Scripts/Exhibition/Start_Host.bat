@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not exist "ArtisticSW2026.exe" goto missing
echo TimeLiner LAN host - UDP 7777
echo Use the wired adapter's IPv4 address on the guest PC.
ipconfig | findstr /i "IPv4"
start "" "ArtisticSW2026.exe" -Exhibition -Host -port=7777
echo Close this window after noting the host address.
pause
popd
exit /b 0
:missing
echo Place this launcher next to ArtisticSW2026.exe in the Windows package.
pause
popd
exit /b 1
