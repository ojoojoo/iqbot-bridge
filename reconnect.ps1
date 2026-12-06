# Drop the link deliberately, then time how long the bridge takes to
# bring it back. If the board remembered which connect strategy works,
# this is one rung of the ladder rather than three.
$iqbotHost = if ($env:IQBOT_HOST) { $env:IQBOT_HOST.Trim() } else { "iqbot.domain.local" }
$base = "http://$iqbotHost"

function Hit($p, $t = 40) {
  try { return (Invoke-WebRequest -Uri ($base + $p) -TimeoutSec $t -UseBasicParsing).Content }
  catch { return ("failed: " + $_.Exception.Message) }
}

Write-Output ("disconnect: " + (Hit "/api/disconnect" 20))
Start-Sleep -Seconds 2

$t0 = Get-Date
foreach ($i in 1..12) {
  $r = Hit "/api/sensors" 40
  $ms = [int]((Get-Date) - $t0).TotalMilliseconds
  if ($r -match '"ok":true') {
    Write-Output ("  relinked after " + $ms + " ms (try " + $i + ")")
    break
  }
  Write-Output ("  " + $ms.ToString().PadLeft(6) + " ms  " + $r)
  Start-Sleep -Seconds 2
}
