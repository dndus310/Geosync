<#
Runs one test session on this PC with the launcher engine (no source build needed):
a dedicated server (UnrealEditor.exe -server) on L_Lobby plus N headless bot clients.
Bots ready themselves, the lobby travels to L_World, bots wander, and every client logs the
MGRS fixes it receives. Afterwards Tools/compare_mgrs_logs.py checks they all agree with the server.

  powershell -File Tools\run_session.ps1 -Bots 8 -MaxPlayers 8 -Seconds 90

-ClientExe runs the clients from a packaged build (Packaged\Windows\GeoSync50.exe) instead of the
editor; the server stays UnrealEditor.exe -server.

-HostStart tests the host's Start instead of the automatic start: the server waits for MaxPlayers
(StartPlayers = MaxPlayers, so keep MaxPlayers above Bots), the host bot presses Start once all bots
are listed, and the last bot, not the host, presses Start first and must be refused.
-LobbyShot (with -ShotClient) screenshots the rendering client's lobby screen once all bots are listed.
-HostLeave (with -HostStart) tests the handover: the host (bot 1) quits once all bots are listed, the
next in join order must become host and start with the remaining bots. With -ShotClient -ShotIndex 2
the new host screenshots its lobby screen right after the handover.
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
	[string]$Engine = "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe",
	[string]$ClientExe = "",       # packaged client, e.g. Packaged\Windows\GeoSync50.exe
	[int]$MinFreeMB = 0,           # stop starting clients when available memory drops below this
	[int]$LobbyTimeout = 0,        # lobby leaves this many seconds after the first login (with whoever joined)
	[int]$BotMaxFps = 30,          # frame cap for headless bots (uncapped, 50 of them starve each other's startup)
	[switch]$HostStart,            # the host bot starts the travel; a non-host bot tries first and is refused
	[switch]$LobbyShot,            # the rendering client screenshots its lobby screen
	[int]$ShotIndex = 1,           # which bot renders (1: the host; with -HostStart, -ShotIndex = Bots shows a guest)
	[switch]$HostLeave             # with -HostStart: the host quits in the lobby and the next player takes over
)

$ErrorActionPreference = "Stop"
$Project = Resolve-Path (Join-Path $PSScriptRoot "..\GeoSync50.uproject")
$Run = Join-Path $PSScriptRoot ("..\Saved\Sessions\" + (Get-Date -Format "yyyyMMdd-HHmmss"))
New-Item -ItemType Directory -Force $Run | Out-Null
$Run = Resolve-Path $Run
if ($StartPlayers -lt 0) { $StartPlayers = if ($HostStart) { $MaxPlayers } else { $Bots } }
# A packaged client keeps its logs and screenshots under <exe folder>\GeoSync50\Saved.
$ClientSaved = $null
if ($ClientExe) {
	$ClientExe = (Resolve-Path $ClientExe).Path
	# Packaged\Windows\GeoSync50.exe only starts GeoSync50\Binaries\Win64\GeoSync50.exe as a child process,
	# which Stop-Process on the stub leaves running: start the real game executable directly.
	$real = Join-Path (Split-Path $ClientExe) "GeoSync50\Binaries\Win64\GeoSync50.exe"
	if (Test-Path $real) { $ClientExe = $real }
	$ClientSaved = Join-Path (Split-Path (Split-Path (Split-Path $ClientExe))) "Saved"
}

# Another server on the same port would take the clients (ours would move to the next port).
if (Get-NetUDPEndpoint -LocalPort $Port -ErrorAction SilentlyContinue) {
	throw "UDP port $Port is already in use (another server?). Stop it or pass -Port."
}
if ($ShotClient -and (Get-NetTCPConnection -LocalPort $TilePort -State Listen -ErrorAction SilentlyContinue)) {
	throw "TCP port $TilePort is already in use. Stop that tile server or pass -TilePort."
}

# Fresh MGRS logs for this run.
$Logs = Join-Path (Split-Path $Project) "Saved\Logs"
New-Item -ItemType Directory -Force $Logs | Out-Null
# A log still open in another running server stays; only files written during this run are copied later.
Get-ChildItem $Logs -Filter "mgrs-*.jsonl" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
if ($ClientSaved) { Get-ChildItem (Join-Path $ClientSaved "Logs") -Filter "mgrs-*.jsonl" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue }

$tileServer = $null
if ($ShotClient) {
	$tileServer = Start-Process -FilePath "python" -ArgumentList @("-I", "`"$(Join-Path $PSScriptRoot 'terrain\serve_tiles.py')`"", "--port", $TilePort, "--bind", "127.0.0.1") -PassThru -WindowStyle Minimized
	"tile server pid $($tileServer.Id)"
}

$serverArgs = @("`"$Project`"", "/Game/Maps/L_Lobby?StartPlayers=${StartPlayers}?MaxPlayers=${MaxPlayers}?LobbyTimeout=${LobbyTimeout}", "-server", "-port=$Port",
	"-log", "-unattended", "-nosplash", "-abslog=`"$Run\server.log`"")
$server = Start-Process -FilePath $Engine -ArgumentList $serverArgs -PassThru -WindowStyle Minimized
$serverStart = Get-Date  # kept apart: an exited process no longer reports its StartTime
"server pid $($server.Id)"
Start-Sleep -Seconds 25

function Get-FreeMB { [math]::Round((Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1KB) }
$clients = @()
$timeline = @()
$stoppedForMemory = $false
$total = $Bots + $ExtraClients
for ($i = 1; $i -le $total; $i++) {
	$free = Get-FreeMB
	$timeline += @{ clients = $clients.Count; free_mb = $free; t = [math]::Round(((Get-Date) - $serverStart).TotalSeconds) }
	if ($MinFreeMB -gt 0 -and $free -lt $MinFreeMB) {
		"stopping at $($clients.Count) clients: $free MB available (< $MinFreeMB)"
		$stoppedForMemory = $true
		break
	}
	# The rendering client is bot 1: it starts slowest (shaders), so it goes first. Extra clients go last,
	# after the bots have had time to join, so they are the ones refused.
	if ($i -eq $Bots + 1) { Start-Sleep -Seconds 15 }
	$render = $ShotClient -and $i -eq $ShotIndex
	$clientArgs = @("127.0.0.1:$Port", "-nosound", "-geobot", "-geomgrslog",
		"-unattended", "-nosplash", "-abslog=`"$Run\client$i.log`"", "-NAME=Bot$i")
	if ($HostStart -and $i -le $Bots) {
		if ($HostLeave -and $i -eq 1) {
			$clientArgs += "-geohostleave=$Bots"          # the first host quits once everyone is listed
		} elseif ($HostLeave) {
			$clientArgs += "-geohoststart=$($Bots - 1)"   # whoever inherits the role starts with the rest
		} else {
			$clientArgs += "-geohoststart=$Bots"
		}
		if ($i -eq $Bots) { $clientArgs += "-geostarttry" }
	}
	if ($render) {
		$clientArgs += @("-windowed", "-ResX=1600", "-ResY=900", "-geoshot=25", "-geotiles=http://127.0.0.1:$TilePort/tileset.json")
		if ($ShotGo) { $clientArgs += "-geogo=$ShotGo" }
		if ($LobbyShot) { $clientArgs += "-geolobbyshot=$Bots" }
		if ($HostLeave) { $clientArgs += "-geohostshot" }
	} else {
		$clientArgs += "-nullrhi"
		if ($BotMaxFps -gt 0) { $clientArgs += "-ExecCmds=`"t.MaxFPS $BotMaxFps`"" }
	}
	if (-not $ClientExe) { $clientArgs = @("`"$Project`"", "-game") + $clientArgs }
	# A minimized window has a 0 x 0 viewport and Cesium then selects no tiles: the rendering client stays visible.
	$style = if ($render) { "Normal" } else { "Minimized" }
	$exe = if ($ClientExe) { $ClientExe } else { $Engine }
	$clients += Start-Process -FilePath $exe -ArgumentList $clientArgs -PassThru -WindowStyle $style
	if ($render) {
		# The rendering client starts slowest (shaders). Wait until it is in the lobby, so its place in the
		# join order is its place in the start order (the handover test relies on that); at most 90 s.
		$until = (Get-Date).AddSeconds(90)
		do { Start-Sleep -Seconds 1 } while ((Get-Date) -lt $until -and
			-not (Select-String -Path "$Run\client$i.log" -Pattern "Lobby screen shown" -Quiet -ErrorAction SilentlyContinue))
	} else {
		Start-Sleep -Milliseconds 1500
	}
}
"started $($clients.Count) clients"

$cpu0 = if ($server.HasExited) { 0 } else { $server.TotalProcessorTime.TotalSeconds }
$wall0 = Get-Date
# Wait, but stop early if the server goes away (its console window closed, a crash): the rest still cleans up.
$deadline = (Get-Date).AddSeconds($Seconds)
while ((Get-Date) -lt $deadline -and -not $server.HasExited) { Start-Sleep -Seconds 1 }

# Memory snapshot before shutdown (to judge how many bots one PC can host).
$mem = @{ server_exited_early = $server.HasExited }
if (-not $server.HasExited) {
	$server.Refresh()
	$mem.server_mb = [math]::Round($server.WorkingSet64 / 1MB)
	$mem.server_private_mb = [math]::Round($server.PrivateMemorySize64 / 1MB)
	# Server CPU over the measured window, in percent of one core.
	$mem.server_cpu_pct_of_core = [math]::Round(100 * ($server.TotalProcessorTime.TotalSeconds - $cpu0) / ((Get-Date) - $wall0).TotalSeconds)
} else {
	"server exited before the end of the session (exit code $($server.ExitCode)); see server.log"
}
$alive = $clients | Where-Object { -not $_.HasExited }
if ($alive) {
	$ws = $alive | ForEach-Object { $_.Refresh(); $_.WorkingSet64 / 1MB }
	$pv = $alive | ForEach-Object { $_.PrivateMemorySize64 / 1MB }
	$mem.client_mb_avg = [math]::Round(($ws | Measure-Object -Average).Average)
	$mem.client_mb_median = [math]::Round(($ws | Sort-Object)[[int]($ws.Count / 2)])
	$mem.client_private_mb_median = [math]::Round(($pv | Sort-Object)[[int]($pv.Count / 2)])
}
$mem.clients_started = $clients.Count
$mem.clients_alive = @($alive).Count
$mem.stopped_for_memory = $stoppedForMemory
$mem.free_mb_end = Get-FreeMB
$mem.timeline = $timeline
$mem | ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 "$Run\memory.json"

foreach ($p in $clients + $server + @($tileServer | Where-Object { $_ })) { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force } }
Start-Sleep -Seconds 2

$since = $serverStart
Get-ChildItem $Logs -Filter "mgrs-*.jsonl" | Where-Object { $_.CreationTime -ge $since } | Copy-Item -Destination $Run
if ($ClientSaved) { Get-ChildItem (Join-Path $ClientSaved "Logs") -Filter "mgrs-*.jsonl" | Where-Object { $_.CreationTime -ge $since } | Copy-Item -Destination $Run }
& python -I (Join-Path $PSScriptRoot "compare_mgrs_logs.py") $Run
$venv = Join-Path $PSScriptRoot ".venv\Scripts\python.exe"
if ((Test-Path $venv) -and (Test-Path (Join-Path (Split-Path $Project) "Saved\Terrain\bake\bake.json"))) {
	& $venv (Join-Path $PSScriptRoot "terrain\check_session_ground.py") $Run
}
$shots = if ($ClientSaved) { Join-Path $ClientSaved "Screenshots" } else { Join-Path (Split-Path $Project) "Saved\Screenshots" }
if ($ShotClient -and (Test-Path $shots)) {
	Get-ChildItem $shots -Recurse -Filter *.png | Where-Object { $_.LastWriteTime -gt $serverStart } | Copy-Item -Destination $Run
}
"run folder: $Run"
