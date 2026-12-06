# Build the sketch and push it to the bridge over Wi-Fi. No cable.
#
# The target comes from the IQBOT_HOST environment variable, so a real
# hostname never has to be committed. Set it once:
#   setx IQBOT_HOST "iqbot.your.domain"
#
#   ota.ps1                    -> build, then flash IQBOT_HOST
#   ota.ps1 -Target 10.0.0.50  -> same, by address
#   ota.ps1 -SkipBuild         -> push whatever was built last
param(
  [string]$Target = $(if ($env:IQBOT_HOST) { $env:IQBOT_HOST.Trim() } else { "iqbot.domain.local" }),
  [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$base = "http://$Target"

# Generous: the board is single-threaded and a Bluetooth connect blocks
# it for several seconds, so a short timeout reads as "not answering"
# when it is merely busy.
function State($timeout = 25) {
  try { return (Invoke-WebRequest -Uri "$base/api/state" -TimeoutSec $timeout -UseBasicParsing).Content }
  catch { return $null }
}

if (-not $SkipBuild) {
  Write-Output "building..."
  & cmd /c "`"$here\build.bat`"" | Select-String "Sketch uses|Global variables|error:" |
    ForEach-Object { Write-Output ("  " + $_.Line) }
  if ($LASTEXITCODE -ne 0) { Write-Output "build failed"; exit 1 }
}

# arduino-cli puts the binary in a hashed folder under the Arduino cache.
$cache = Join-Path $env:LOCALAPPDATA "arduino\sketches"
$bin = Get-ChildItem $cache -Recurse -Filter "IqbotBridge.ino.bin" -ErrorAction SilentlyContinue |
       Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $bin) { Write-Output "no IqbotBridge.ino.bin found - build first"; exit 1 }

$kb = [int]($bin.Length / 1024)
Write-Output ("firmware: " + $bin.FullName)
Write-Output ("          $kb KB, built " + $bin.LastWriteTime)

$before = State
if (-not $before) { Write-Output "the bridge is not answering at $Target"; exit 1 }
if ($before -match '"fw":"([^"]*)"') { Write-Output ("running now: " + $matches[1]) }
if ($before -match '"uptime":(\d+)')  { $wasUp = [int]$matches[1] } else { $wasUp = -1 }

# Invoke-WebRequest -Form is PowerShell 7 only; this box runs 5.1, where
# building a multipart body by hand is painful and curl.exe is already
# present on every Windows 10 and 11 install.
Write-Output "uploading over the air..."
$curl = Join-Path $env:SystemRoot "System32\curl.exe"
if (-not (Test-Path $curl)) { Write-Output "  curl.exe not found"; exit 1 }

$out = & $curl -s --max-time 180 -F ("firmware=@" + $bin.FullName) "$base/api/ota" 2>&1
Write-Output ("  " + $out)
if ($LASTEXITCODE -ne 0) {
  # curl 52/56 here usually means the board rebooted mid-reply, which is
  # success as far as the firmware is concerned - the check below settles it.
  Write-Output ("  curl exit " + $LASTEXITCODE + " - checking whether it took anyway")
}

Write-Output "waiting for it to come back..."
Start-Sleep -Seconds 6
foreach ($i in 1..20) {
  $after = State
  if ($after) {
    $fw = if ($after -match '"fw":"([^"]*)"') { $matches[1] } else { "?" }
    $up = if ($after -match '"uptime":(\d+)') { [int]$matches[1] } else { -1 }
    if ($up -lt $wasUp -or $wasUp -lt 0) {
      Write-Output ("  back up, running $fw, uptime ${up}s")
      exit 0
    }
  }
  Start-Sleep -Seconds 3
}
Write-Output "  it did not come back within a minute - check the serial console"
exit 1
