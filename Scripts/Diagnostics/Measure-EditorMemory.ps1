<#
.SYNOPSIS
Sample editor and system memory together during map loads, PIE, and after exit.
.EXAMPLE
.\Scripts\Diagnostics\Measure-EditorMemory.ps1 -Samples 30 -IntervalSeconds 5 | Format-Table
.NOTES
Windows only. Read-only. Process private bytes are part of system commit.
HandleDelta is the change since the preceding sample for the current leader.
#>
[CmdletBinding()]
param(
    [ValidateRange(1, 720)][int]$Samples = 3,
    [ValidateRange(1, 600)][int]$IntervalSeconds = 10
)

$previous = @{}
for ($i = 0; $i -lt $Samples; $i++) {
    if ($i -gt 0) { Start-Sleep -Seconds $IntervalSeconds }
    $memory = Get-CimInstance -ClassName Win32_PerfFormattedData_PerfOS_Memory -ErrorAction Stop
    $processes = Get-Process
    $leader = $processes | Sort-Object HandleCount -Descending | Select-Object -First 1
    $editors = @($processes | Where-Object { $_.ProcessName -in 'UnrealEditor', 'UnrealEditor-Cmd' })
    $editorPrivate = ($editors | Measure-Object -Property PrivateMemorySize64 -Sum).Sum
    $editorResident = ($editors | Measure-Object -Property WorkingSet64 -Sum).Sum
    $counts = @{}
    foreach ($process in $processes) {
        $counts["$($process.ProcessName)/$($process.Id)"] = $process.HandleCount
    }
    $key = "$($leader.ProcessName)/$($leader.Id)"
    [pscustomobject]@{
        Time = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
        FreeMB = $memory.AvailableMBytes
        CommitMB = [int]($memory.CommittedBytes / 1MB)
        LimitMB = [int]($memory.CommitLimit / 1MB)
        PagedPoolMB = [int]($memory.PoolPagedBytes / 1MB)
        NonPagedPoolMB = [int]($memory.PoolNonpagedBytes / 1MB)
        Editors = $editors.Count
        EditorPrivateMB = [int]($editorPrivate / 1MB)
        EditorWorkingSetMB = [int]($editorResident / 1MB)
        HandleLeader = $key
        Handles = $counts[$key]
        HandleDelta = if ($previous.ContainsKey($key)) { $counts[$key] - $previous[$key] }
    }
    $previous = $counts
}
