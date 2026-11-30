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
	[switch]$ShotClient,           # bot 1 renders: tiles, GeoGo, screenshots
	[string]$ShotGo = "",          # MGRS for the rendering client to GeoGo to (e.g. Namsan 52SCG2228857923)
	[int]$TilePort = 8080,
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

$tileServer = $null
if ($ShotClient) {
	$tileServer = Start-Process -FilePath "python" -ArgumentList @("-I", "`"$(Join-Path $PSScriptRoot 'terrain\serve_tiles.py')`"", "--port", $TilePort, "--bind", "127.0.0.1") -PassThru -WindowStyle Minimized
	"tile server pid $($tileServer.Id)"
}

$serverArgs = @("`"$Project`"", "/Game/Maps/L_Lobby?StartPlayers=${StartPlayers}?MaxPlayers=${MaxPlayers}", "-server", "-port=$Port",
	"-log", "-unattended", "-nosplash", "-abslog=`"$Run\server.log`"")
$server = Start-Process -FilePath $Engine -ArgumentList $serverArgs -PassThru -WindowStyle Minimized
"server pid $($server.Id)"
Start-Sleep -Seconds 25

$clients = @()
$total = $Bots + $ExtraClients
for ($i = 1; $i -le $total; $i++) {
	# The rendering client is bot 1: it starts slowest (shaders), so it goes first. Extra clients go last,
	# after the bots have had time to join, so they are the ones refused.
	if ($i -eq $Bots + 1) { Start-Sleep -Seconds 15 }
	$render = $ShotClient -and $i -eq 1
	$clientArgs = @("`"$Project`"", "127.0.0.1:$Port", "-game", "-nosound", "-geobot", "-geomgrslog",
		"-unattended", "-nosplash", "-abslog=`"$Run\client$i.log`"", "-NAME=Bot$i")
	if ($render) {
		$clientArgs += @("-windowed", "-ResX=1600", "-ResY=900", "-geoshot=25", "-geotiles=http://127.0.0.1:$TilePort/tileset.json")
		if ($ShotGo) { $clientArgs += "-geogo=$ShotGo" }
	} else {
		$clientArgs += "-nullrhi"
	}
	# A minimized window has a 0 x 0 viewport and Cesium then selects no tiles: the rendering client stays visible.
	$style = if ($render) { "Normal" } else { "Minimized" }
	$clients += Start-Process -FilePath $Engine -ArgumentList $clientArgs -PassThru -WindowStyle $style
	Start-Sleep -Milliseconds $(if ($render) { 8000 } else { 1500 })
}
"started $($clients.Count) clients"

Start-Sleep -Seconds $Seconds

# Memory snapshot before shutdown (to judge how many bots one PC can host).
$mem = @{ server_mb = [math]::Round((Get-Process -Id $server.Id).WorkingSet64 / 1MB) }
$alive = $clients | Where-Object { -not $_.HasExited }
if ($alive) { $mem.client_mb_avg = [math]::Round((($alive | ForEach-Object { (Get-Process -Id $_.Id).WorkingSet64 }) | Measure-Object -Average).Average / 1MB) }
$mem.clients_alive = @($alive).Count
$mem | ConvertTo-Json | Set-Content -Encoding utf8 "$Run\memory.json"

foreach ($p in $clients + $server + @($tileServer | Where-Object { $_ })) { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force } }
Start-Sleep -Seconds 2

Copy-Item (Join-Path $Logs "mgrs-*.jsonl") $Run -ErrorAction SilentlyContinue
& python -I (Join-Path $PSScriptRoot "compare_mgrs_logs.py") $Run
$venv = Join-Path $PSScriptRoot ".venv\Scripts\python.exe"
if ((Test-Path $venv) -and (Test-Path (Join-Path (Split-Path $Project) "Saved\Terrain\bake\bake.json"))) {
	& $venv (Join-Path $PSScriptRoot "terrain\check_session_ground.py") $Run
}
$shots = Join-Path (Split-Path $Project) "Saved\Screenshots"
if ($ShotClient -and (Test-Path $shots)) {
	Get-ChildItem $shots -Recurse -Filter *.png | Where-Object { $_.LastWriteTime -gt $server.StartTime } | Copy-Item -Destination $Run
}
"run folder: $Run"
