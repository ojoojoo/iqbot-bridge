# Watch uptime. If it ever goes backwards the board rebooted - which on
# a freshly-changed power supply means a brownout, not a software fault.
$iqbotHost = if ($env:IQBOT_HOST) { $env:IQBOT_HOST.Trim() } else { "iqbot.domain.local" }
foreach ($i in 1..4) {
  try {
    $c = (Invoke-WebRequest -Uri "http://$iqbotHost/api/state" -TimeoutSec 10 -UseBasicParsing).Content
    $up = if ($c -match '"uptime":(\d+)') { $matches[1] } else { "?" }
    $rs = if ($c -match '"rssi":(-?\d+)') { $matches[1] } else { "?" }
    $hp = if ($c -match '"heap":(\d+)') { $matches[1] } else { "?" }
    Write-Output ("uptime " + $up.PadLeft(5) + " s    rssi " + $rs.PadLeft(4) + " dBm    heap " + $hp)
  } catch {
    Write-Output ("unreachable: " + $_.Exception.Message)
  }
  if ($i -lt 4) { Start-Sleep -Seconds 10 }
}
