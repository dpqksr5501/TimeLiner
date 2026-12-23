@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
if not exist "ArtisticSW2026.exe" (
    echo Keep this file in the Windows game folder.
    pause
    exit /b 1
)
:address
set "SERVER_IP="
set /p "SERVER_IP=Server public IPv4 (without port): "
powershell.exe -NoProfile -Command "$v=$env:SERVER_IP; $ip=$null; if (![Net.IPAddress]::TryParse($v,[ref]$ip) -or $ip.AddressFamily -ne 'InterNetwork' -or $ip.ToString() -cne $v) {exit 1}; $a,$b,$c,$d=$ip.GetAddressBytes(); if ($a -in 0,10,127 -or $a -ge 224 -or ($a -eq 100 -and $b -ge 64 -and $b -le 127) -or ($a -eq 169 -and $b -eq 254) -or ($a -eq 172 -and $b -ge 16 -and $b -le 31) -or ($a -eq 192 -and ($b -eq 168 -or ($b -eq 0 -and $c -eq 2))) -or ($a -eq 198 -and ($b -in 18,19 -or ($b -eq 51 -and $c -eq 100))) -or ($a -eq 203 -and $b -eq 0 -and $c -eq 113)) {exit 1}; exit 0"
if errorlevel 1 (
    echo Enter a valid public IPv4 address, without http, port or room code.
    goto address
)
start "" "ArtisticSW2026.exe" -Exhibition -RemoteClient=%SERVER_IP% -NoSteam
popd
exit /b 0
