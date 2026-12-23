# Verify the Development game package without touching the ordinary Room saves.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$WindowsFolder, [switch]$Render)

$ErrorActionPreference = 'Stop'
$game = (Resolve-Path -LiteralPath (Join-Path $WindowsFolder 'ArtisticSW2026\Binaries\Win64\ArtisticSW2026.exe')).Path
$logRoot = Join-Path $PSScriptRoot ("..\..\Saved\ExhibitionTests\" + (Get-Date -Format 'yyyyMMdd_HHmmss_fff'))
$logRoot = (New-Item -ItemType Directory -Path $logRoot).FullName
Write-Output "Logs $logRoot"

function Start-ExhibitionTestProcess([string]$role, [string]$options, [int]$seconds) {
    $log = Join-Path $logRoot "$role.log"
    $profile = Join-Path $logRoot $role
    $arguments = ('{0} -seconds={1} -unattended -NoSplash -NoSound -NullRHI -NoSteam -NoPause -UserDir="{2}" -abslog="{3}" -ExecCmds="t.MaxFPS 30"' -f $options,$seconds,$profile,$log)
    if ($Render -and $role -ne 'Normal') {
        $warmup = if ($role -eq 'Host') { 20 } else { 8 }
        $arguments = $arguments.Replace('-NullRHI', '-RenderOffscreen -windowed -ResX=960 -ResY=540')
        $arguments += ' -SWProfileLevel -SWProfileLevelMap=Lv_SampleBuild -SWProfileLevelFrames=15 -SWProfileLevelWarmup={0} -SWProfileScreenshot -SWProfileScreenshotName="{1}"' -f $warmup,(Join-Path $logRoot "$role.png")
    }
    Start-Process -FilePath $game -WorkingDirectory (Split-Path -Parent $game) -ArgumentList $arguments -WindowStyle Hidden -PassThru
}
function Assert-ExhibitionLog([string]$role, [string]$pattern) {
    if (!(Select-String -LiteralPath (Join-Path $logRoot "$role.log") -Pattern $pattern -Quiet)) {
        throw "$role missing $pattern"
    }
}
function Wait-ExhibitionExit([System.Diagnostics.Process]$process) {
    if (!$process.WaitForExit(180000)) { throw "Timeout waiting for PID $($process.Id)" }
    if ($process.ExitCode -ne 0) { throw "PID $($process.Id) exited with $($process.ExitCode)" }
}
$normal = Start-ExhibitionTestProcess 'Normal' '' 5
Wait-ExhibitionExit $normal
Assert-ExhibitionLog Normal 'LoadMap: /Game/Level/ConnectionLobby'
if (Select-String -LiteralPath (Join-Path $logRoot 'Normal.log') -Pattern 'Exhibition Role=|Exhibition ListenReady' -Quiet) { throw 'Normal mode entered exhibition' }
Write-Output 'PASS normal lobby'
$server = Start-ExhibitionTestProcess 'Host' '-Exhibition -Host -port=7777' 75
$deadline = (Get-Date).AddSeconds(85)
$hostLog = Join-Path $logRoot 'Host.log'
do {
    Start-Sleep -Seconds 1
    if ($server.HasExited -or (Get-Date) -ge $deadline) { throw 'Listen host failed to become ready' }
} until ((Test-Path -LiteralPath $hostLog) -and (Select-String -LiteralPath $hostLog -Pattern 'Exhibition ListenReady Map=Lv_SampleBuild Port=7777' -Quiet))
Write-Output 'PASS listen host ready'
$guest = Start-ExhibitionTestProcess 'Guest' '-Exhibition -Join=127.0.0.1' 30
Wait-ExhibitionExit $guest
Wait-ExhibitionExit $server
Assert-ExhibitionLog Host 'InitGame Map=Lv_SampleBuild NetMode=ListenServer RequiredPlayers=2 MaxPlayers=2'
Assert-ExhibitionLog Host 'PlayerIndex=0 .*Possessed=true'
Assert-ExhibitionLog Host 'PlayerIndex=1 .*Possessed=true'
Assert-ExhibitionLog Host 'PlayerIndex=1 .*RegisteredPlayers=2'
Assert-ExhibitionLog Guest 'LoadMap: .*Lv_SampleBuild'
Assert-ExhibitionLog Guest 'Flow=ClientReady'
Assert-ExhibitionLog Guest 'Flow=GuestJoin .*Result=Playing'
foreach ($role in @('Host','Guest')) {
    if ($Render -and !(Test-Path -LiteralPath (Join-Path $logRoot "$role.png"))) {
        throw "$role screenshot missing"
    }
    if (Select-String -LiteralPath (Join-Path $logRoot "$role.log") -Pattern 'Phase=PublicIP|Phase=ServerStart Result=Started|Fatal error:|Ensure condition failed|Flow=RoomSetup .*Result=Failed' -Quiet) {
        throw "$role reported a runtime error or started the online room flow"
    }
}
Write-Output 'PASS two-player loopback, possession, readiness and online room isolation'
