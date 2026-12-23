# Run from the development PC after an editor build and Windows client package.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$WindowsFolder)

$ErrorActionPreference = 'Stop'
$project = (Resolve-Path -LiteralPath "$PSScriptRoot\..\..").Path
$engine = if ($env:SW_UE_LAUNCHER_ROOT) { $env:SW_UE_LAUNCHER_ROOT } else { "$env:ProgramFiles\Epic Games\UE_5.8" }
$editor = (Resolve-Path -LiteralPath "$engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe").Path
$game = (Resolve-Path -LiteralPath "$WindowsFolder\ArtisticSW2026\Binaries\Win64\ArtisticSW2026.exe").Path
if (Get-NetUDPEndpoint -LocalPort 7777 -ErrorAction SilentlyContinue) { throw 'UDP 7777 is in use' }
$logs = (New-Item -ItemType Directory -Path "$project\Saved\RemoteTests\$(Get-Date -Format yyyyMMdd_HHmmss_fff)").FullName
Write-Output "Logs $logs"

function Wait-OnlineMarker([string]$role, [string]$pattern, [System.Diagnostics.Process]$process, [int]$timeout) {
    $deadline = (Get-Date).AddSeconds($timeout)
    $log = "$logs\$role.log"
    do {
        Start-Sleep -Seconds 1
        if ($process.HasExited -or (Get-Date) -gt $deadline) { throw "$role did not reach $pattern" }
    } until ((Test-Path -LiteralPath $log) -and (Select-String -LiteralPath $log -Pattern $pattern -Quiet))
    Write-Output "PASS $role $pattern"
}
function Start-OnlineTestClient([string]$role, [string]$option) {
    # Drive the real Development game input, then call the existing menu action once.
    $commands = @(
        't.MaxFPS 20'
        'DisableAllScreenMessages'
        (('defer ' * 145) + 'obj list class=Cannon')
        (('defer ' * 150) + 'obj list class=ShipBoardingPoint')
        (('defer ' * 70) + "shot showui filename='$logs\${role}_HUD.png' -nosuffix")
        (('defer ' * 90) + 'Input.+key Escape 1')
        (('defer ' * 91) + 'Input.-key Escape')
        (('defer ' * 113) + "shot showui filename='$logs\${role}_Menu.png' -nosuffix")
    )
    if ($role -eq 'Local') { $commands += (('defer ' * 440) + 'ke WBP_PauseMenu_C Restart') }
    $arguments = '-Exhibition {0} -NoSteam -NoSplash -NoSound -unattended -RenderOffscreen -windowed -ResX=1280 -ResY=720 -seconds=100 -UserDir="{1}\{2}" -abslog="{1}\{2}.log" -ExecCmds="{3}"' -f $option,$logs,$role,($commands -join ',')
    Start-Process -FilePath $game -WorkingDirectory (Split-Path -Parent $game) -WindowStyle Hidden -ArgumentList $arguments -PassThru
}

$arguments = '"{0}\ArtisticSW2026.uproject" /Game/GameplayAbilitySystem/Lv_SampleBuild -server -SWExhibitionServer -port=7777 -multihome=127.0.0.1 -NoSteam -NoSound -NullRHI -NoSplash -DisablePython -nop4 -unattended -seconds=120 -abslog="{1}\Server.log" -UserDir="{1}\Server"' -f $project,$logs
$server = Start-Process -FilePath $editor -WindowStyle Hidden -ArgumentList $arguments -PassThru
Wait-OnlineMarker Server 'ExhibitionServer Ready Map=Lv_SampleBuild Port=7777' $server 240
$local = Start-OnlineTestClient Local '-LocalClient'
Wait-OnlineMarker Local 'Flow=ClientReady' $local 80
$remote = Start-OnlineTestClient Remote '-RemoteClient=127.0.0.1'
Wait-OnlineMarker Remote 'Flow=ClientReady' $remote 65
foreach ($process in @($local,$remote,$server)) {
    if (!$process.WaitForExit(180000) -or $process.ExitCode -ne 0) { throw "Process $($process.Id) did not exit successfully" }
}
foreach ($role in 'Local','Remote') {
    if ((Select-String -LiteralPath "$logs\$role.log" -Pattern 'Flow=ClientReady').Count -lt 2) { throw "$role did not rejoin" }
    # Cooked clients must have live child actors, not only DESTROYED_* placeholders.
    foreach ($name in 'CannonPoint_', 'BoardingPoint_') {
        if (!(Select-String -LiteralPath "$logs\$role.log" -Pattern "PersistentLevel\.$name" -Quiet)) {
            throw "$role missing $name in Lv_SampleBuild"
        }
    }
    foreach ($screen in 'Menu','HUD') {
        if (!(Test-Path -LiteralPath "$logs\${role}_$screen.png")) { throw "Missing $role $screen" }
    }
}
foreach ($pattern in 'StartPlay World=Lv_SampleBuild NetMode=DedicatedServer PlayerCount=0','PlayerIndex=0 .*Possessed=true','PlayerIndex=1 .*Possessed=true','RegisteredPlayers=2') {
    if ((Select-String -LiteralPath "$logs\Server.log" -Pattern $pattern).Count -lt 2) { throw "Server missing $pattern before or after restart" }
}
if (Select-String -Path "$logs\*.log" -Pattern 'Ensure condition failed|Fatal error:|NetworkFailure:|SerializeNewActor failed|Actor channel failed|Flow=RoomSetup .*Result=Failed|Invalid single-player menu' -Quiet) { throw 'Unexpected runtime failure' }
Write-Output 'PASS dedicated server, separate local and remote client slots, possession and shared restart'
