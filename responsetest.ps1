# With the robot unreachable, every request used to block for ~15 s
# while the connect ladder ran inside the handler. Time them now.
$iqbotHost = if ($env:IQBOT_HOST) { $env:IQBOT_HOST.Trim() } else { "iqbot.domain.local" }
$base = "http://$iqbotHost"

foreach ($i in 1..6) {
  $t0 = Get-Date
  try {
    $r = (Invoke-WebRequest -Uri ($base + "/api/sensors") -TimeoutSec 30 -UseBasicParsing).Content
  } catch {
    $r = "failed: " + $_.Exception.Message
  }
  $ms = [int]((Get-Date) - $t0).TotalMilliseconds
  Write-Output ($ms.ToString().PadLeft(6) + " ms   " + $r)
  Start-Sleep -Seconds 4
}

Write-Output ""
Write-Output "--- still responsive? ---"
$t0 = Get-Date
try {
  $s = (Invoke-WebRequest -Uri ($base + "/api/state") -TimeoutSec 15 -UseBasicParsing).Content
  $ms = [int]((Get-Date) - $t0).TotalMilliseconds
  $fw = if ($s -match '"fw":"([^"]*)"') { $matches[1] } else { "?" }
  $up = if ($s -match '"uptime":(\d+)') { $matches[1] } else { "?" }
  Write-Output ("state in " + $ms + " ms   fw " + $fw + "   uptime " + $up + "s")
} catch {
  Write-Output ("state failed: " + $_.Exception.Message)
}
