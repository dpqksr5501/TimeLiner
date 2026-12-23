@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
if not exist "ArtisticSW2026.exe" goto missing
:address
set "LAN_IP=192.168.0.10"
set /p "LAN_IP=Host IPv4 [192.168.0.10]: "
powershell.exe -NoProfile -Command "$v=$env:LAN_IP; $ip=$null; if ($v -cmatch '^(10[.]|192[.]168[.]|172[.](1[6-9]|2[0-9]|3[01])[.]|127[.]0[.]0[.]1$)' -and [Net.IPAddress]::TryParse($v,[ref]$ip) -and $ip.ToString() -ceq $v -and $ip.AddressFamily -eq 'InterNetwork') {exit 0}; exit 1"
if errorlevel 1 (
    echo Enter the private IPv4 address shown on the host PC, without a port.
    goto address
)
start "" "ArtisticSW2026.exe" -Exhibition -Join=%LAN_IP%
popd
exit /b 0
:missing
echo Place this launcher next to ArtisticSW2026.exe in the Windows package.
pause
popd
exit /b 1
