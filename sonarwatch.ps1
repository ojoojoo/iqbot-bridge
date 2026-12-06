# Sample the sonars. Each /api/sensors now takes six sonar reads inside
# the firmware, so this is slower per call but should be steady rather
# than flickering between a value and zero.
$iqbotHost = if ($env:IQBOT_HOST) { $env:IQBOT_HOST.Trim() } else { "iqbot.domain.local" }
$base = "http://$iqbotHost"

function Sens() {
  try { return (Invoke-WebRequest -Uri ($base + "/api/sensors") -TimeoutSec 30 -UseBasicParsing).Content }
  catch { return ("failed: " + $_.Exception.Message) }
}

# First call after a reboot only wakes the Bluetooth radio.
foreach ($i in 1..4) {
  if ((Sens) -match '"ok":true') { break }
  Start-Sleep -Seconds 5
}

Write-Output "   #     L     C     R"
foreach ($i in 1..6) {
  $r = Sens
  if ($r -match '"l":(-?\d+),"c":(-?\d+),"r":(-?\d+)') {
    Write-Output ("  " + $i.ToString().PadLeft(2) + "  " + $matches[1].PadLeft(4) +
                  "  " + $matches[2].PadLeft(4) + "  " + $matches[3].PadLeft(4))
  } else {
    Write-Output ("  " + $i.ToString().PadLeft(2) + "  " + $r)
  }
}
