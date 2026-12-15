# Fail fast (Docs/Releases.md): dot-sourced by every *_test.ps1. DIFailedLong is true once any of the given
# logs has held a "DI TEST FAILED" line for the grace time (60 s; $env:DI_FAILFAST_GRACE sets the seconds,
# 0 turns it off), so a test that has already failed stops instead of sitting out its timeout.
# (PR #405 wired every test to this file but never committed it: 0.11.0's first package run couldn't
# start a single check.)

if (-not (Get-Variable -Name DIFailSeen -Scope Script -ErrorAction SilentlyContinue)) { $script:DIFailSeen = @{} }

function DIFailedLong([string[]]$Logs)
{
	$Grace = 60
	if ($env:DI_FAILFAST_GRACE -ne $null -and $env:DI_FAILFAST_GRACE -ne "") { $Grace = [int]$env:DI_FAILFAST_GRACE }
	if ($Grace -le 0) { return $false }
	foreach ($L in $Logs)
	{
		if (-not $L -or -not (Test-Path $L)) { continue }
		$Item = Get-Item $L
		# (Keyed by the file and when it was made: a test that runs its log again starts afresh.)
		$Key = "$($Item.FullName)|$($Item.CreationTimeUtc.Ticks)"
		if (-not $script:DIFailSeen.ContainsKey($Key))
		{
			$Text = ""
			try
			{
				# (The game still has the log open for writing: read it with shared access.)
				$S = [System.IO.File]::Open($Item.FullName, 'Open', 'Read', 'ReadWrite')
				$R = New-Object System.IO.StreamReader($S)
				$Text = $R.ReadToEnd()
				$R.Close(); $S.Close()
			}
			catch { continue }
			if ($Text -match "DI TEST FAILED") { $script:DIFailSeen[$Key] = Get-Date }
		}
		if ($script:DIFailSeen.ContainsKey($Key) -and ((Get-Date) - $script:DIFailSeen[$Key]).TotalSeconds -ge $Grace) { return $true }
	}
	return $false
}

# Closing a test's games (build 38: coop_test stopped only the packaged launcher, so its guest game ran on
# into load_test and halved the measured fps). The packaged exe is a launcher whose child is the game
# itself (DeadIron-Win64-Shipping.exe), so stopping the launcher's PID leaves the game running.
# DIStopTree stops the given PIDs and every process descended from them, even after the launcher has
# exited (the orphaned child still names it as its parent). Only those processes: never by name, so other
# copies' editors and games on the same PC are left alone. With $WinDir, only processes whose exe is under
# that folder are stopped (a guard in case Windows has reused a dead launcher's PID).
function DIStopTree([int[]]$Pids, [string]$WinDir = "")
{
	$Root = if ($WinDir) { [System.IO.Path]::GetFullPath($WinDir).TrimEnd('\') + '\' } else { "" }
	$All = @(Get-CimInstance Win32_Process -ErrorAction SilentlyContinue)
	$Kill = New-Object System.Collections.Generic.List[int]
	$Queue = New-Object System.Collections.Generic.Queue[int]
	foreach ($P in $Pids) { if ($P -gt 0) { $Queue.Enqueue($P) } }
	while ($Queue.Count -gt 0)
	{
		$Id = $Queue.Dequeue()
		if ($Kill.Contains($Id)) { continue }
		$Kill.Add($Id)
		foreach ($C in $All) { if ($C.ParentProcessId -eq $Id -and $C.ProcessId -ne $Id) { $Queue.Enqueue([int]$C.ProcessId) } }
	}
	foreach ($Id in $Kill)
	{
		$Live = Get-Process -Id $Id -ErrorAction SilentlyContinue
		if ($Live -and $Root)
		{
			$Path = ($All | Where-Object { $_.ProcessId -eq $Id } | Select-Object -First 1).ExecutablePath
			if (-not $Path -or -not $Path.StartsWith($Root, [System.StringComparison]::OrdinalIgnoreCase)) { continue }
		}
		if ($Live) { Write-Host "Closing $($Live.ProcessName) ($Id)"; Stop-Process -Id $Id -Force -ErrorAction SilentlyContinue }
	}
}

# Games started from this package's folder (its launcher and the game under it). A timed check (load,
# perf) waits until none is left from an earlier check, so it measures one game alone; after $WaitSec it
# closes the stragglers itself, since they can only be earlier checks' games of this same package.
function DIPackageGames([string]$WinDir)
{
	$Root = [System.IO.Path]::GetFullPath($WinDir).TrimEnd('\') + '\'
	@(Get-CimInstance Win32_Process -ErrorAction SilentlyContinue | Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($Root, [System.StringComparison]::OrdinalIgnoreCase) })
}
function DIWaitPackageGamesClosed([string]$WinDir, [int]$WaitSec = 90)
{
	$By = (Get-Date).AddSeconds($WaitSec)
	while ((DIPackageGames $WinDir).Count -gt 0 -and (Get-Date) -lt $By) { Start-Sleep -Seconds 3 }
	$Left = DIPackageGames $WinDir
	if ($Left.Count -gt 0)
	{
		Write-Warning "Earlier checks' games still open after $WaitSec s: closing them before timing"
		DIStopTree ($Left | ForEach-Object { [int]$_.ProcessId }) $WinDir
		Start-Sleep -Seconds 3
	}
}
