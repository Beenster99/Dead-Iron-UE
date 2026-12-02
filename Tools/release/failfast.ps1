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
