<#
Runs one test session on this PC with the launcher engine (no source build needed):
a dedicated server (UnrealEditor.exe -server) on L_Lobby plus N headless bot clients.
Bots ready themselves, the lobby travels to L_World, bots wander, and every client logs the
MGRS fixes it receives. Afterwards Tools/compare_mgrs_logs.py checks they all agree with the server.

  powershell -File Tools\run_session.ps1 -Bots 8 -MaxPlayers 8 -Seconds 90
#>
param(
	[int]$Bots = 8,
	[int]$MaxPlayers = 50,
	[int]$StartPlayers = -1,       # default: all bots
	[int]$ExtraClients = 0,        # clients beyond MaxPlayers, expected to be refused
	[int]$Seconds = 90,            # how long to keep the session after the bots join
	[int]$Port = 7777,
	[string]$Engine = "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe"
)

$ErrorActionPreference = "Stop"
$Project = Resolve-Path (Join-Path $PSScriptRoot "..\GeoSync50.uproject")
$Run = Join-Path $PSScriptRoot ("..\Saved\Sessions\" + (Get-Date -Format "yyyyMMdd-HHmmss"))
New-Item -ItemType Directory -Force $Run | Out-Null
$Run = Resolve-Path $Run
if ($StartPlayers -lt 0) { $StartPlayers = $Bots }

# Fresh MGRS logs for this run.
$Logs = Join-Path (Split-Path $Project) "Saved\Logs"
New-Item -ItemType Directory -Force $Logs | Out-Null
Get-ChildItem $Logs -Filter "mgrs-*.jsonl" -ErrorAction SilentlyContinue | Remove-Item -Force

$serverArgs = @("`"$Project`"", "/Game/Maps/L_Lobby?StartPlayers=${StartPlayers}?MaxPlayers=${MaxPlayers}", "-server", "-port=$Port",
	"-log", "-unattended", "-nosplash", "-abslog=`"$Run\server.log`"")
$server = Start-Process -FilePath $Engine -ArgumentList $serverArgs -PassThru -WindowStyle Minimized
"server pid $($server.Id)"
Start-Sleep -Seconds 25

$clients = @()
$total = $Bots + $ExtraClients
for ($i = 1; $i -le $total; $i++) {
	$clientArgs = @("`"$Project`"", "127.0.0.1:$Port", "-game", "-nullrhi", "-nosound", "-geobot", "-geomgrslog",
		"-unattended", "-nosplash", "-abslog=`"$Run\client$i.log`"", "-NAME=Bot$i")
	$clients += Start-Process -FilePath $Engine -ArgumentList $clientArgs -PassThru -WindowStyle Minimized
	Start-Sleep -Milliseconds 1500
}
"started $($clients.Count) clients"

Start-Sleep -Seconds $Seconds

# Memory snapshot before shutdown (to judge how many bots one PC can host).
$mem = @{ server_mb = [math]::Round((Get-Process -Id $server.Id).WorkingSet64 / 1MB) }
$alive = $clients | Where-Object { -not $_.HasExited }
if ($alive) { $mem.client_mb_avg = [math]::Round((($alive | ForEach-Object { (Get-Process -Id $_.Id).WorkingSet64 }) | Measure-Object -Average).Average / 1MB) }
$mem.clients_alive = @($alive).Count
$mem | ConvertTo-Json | Set-Content -Encoding utf8 "$Run\memory.json"

foreach ($p in $clients + $server) { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force } }
Start-Sleep -Seconds 2

Copy-Item (Join-Path $Logs "mgrs-*.jsonl") $Run -ErrorAction SilentlyContinue
& python -I (Join-Path $PSScriptRoot "compare_mgrs_logs.py") $Run
"run folder: $Run"
