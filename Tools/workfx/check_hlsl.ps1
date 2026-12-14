# Compiles every section of niagara_workfx.hlsl by itself with the Windows SDK's dxc, its pins as a function's
# parameters, so a typing mistake shows before the text is pasted into the Niagara editor.
#   powershell -ExecutionPolicy Bypass -File Tools\workfx\check_hlsl.ps1
$Dxc = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\dxc.exe" | Sort-Object FullName | Select-Object -Last 1
if (-not $Dxc) { Write-Host "No dxc.exe (Windows SDK)"; exit 2 }
$Text = Get-Content -Raw (Join-Path $PSScriptRoot "niagara_workfx.hlsl")
$Bad = 0
foreach ($S in ($Text -split '(?m)^//== ' | Select-Object -Skip 1)) {
	$Name = ($S -split "`r?`n")[0].Trim()
	$In = [regex]::Match($S, '(?m)^//in (.*?)\r?$').Groups[1].Value
	$Out = [regex]::Match($S, '(?m)^//out (.*?)\r?$').Groups[1].Value
	$Ins = $In -split ',\s*'; $Outs = $Out -split ',\s*'
	$Call = ($Ins | ForEach-Object { $t, $n = $_ -split ' '; "($t)Src[$([array]::IndexOf($Ins, $_))]" -replace '\(float3\)(.*)', '$1.xyz' -replace '\(float2\)(.*)', '$1.xy' -replace '\(float4\)(.*)', '$1' -replace '\((float|int)\)(.*)', '($1)$2.x' }) + ($Outs | ForEach-Object { "o_" + ($_ -split ' ')[1] })
	$Decl = ($Outs | ForEach-Object { $t, $n = $_ -split ' '; "$t o_$n;" }) -join ' '
	$Use = ($Outs | ForEach-Object { $t, $n = $_ -split ' '; "Dst[$([array]::IndexOf($Outs, $_))] = " + $(if ($t -eq 'float4') { "o_$n" } elseif ($t -eq 'float3') { "float4(o_$n, 0)" } elseif ($t -eq 'float2') { "float4(o_$n, 0, 0)" } else { "float4(o_$n, 0, 0, 0)" }) + ';' }) -join ' '
	$Src = "StructuredBuffer<float4> Src; RWStructuredBuffer<float4> Dst;`nfloat rand(float m) { return m * 0.5; }`nvoid Body($In, " + (($Outs | ForEach-Object { "out $_" }) -join ', ') + ")`n{`n$S`n}`n[numthreads(1,1,1)] void main() { $Decl Body(" + ($Call -join ', ') + "); $Use }"
	# (The section's first line is its name: a comment here.)
	$Src = $Src.Replace("{`n$Name", "{`n// $Name")
	$F = Join-Path $env:TEMP "workfx_$Name.hlsl"
	Set-Content -Encoding ascii $F $Src
	$R = & $Dxc.FullName -nologo -T cs_6_0 -E main -Fo "$F.o" $F
	if ($LASTEXITCODE -ne 0) { $Bad++; Write-Host "FAILED $Name"; $R | Write-Host } else { Write-Host "ok $Name" }
}
exit $Bad
