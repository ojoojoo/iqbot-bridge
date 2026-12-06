# Turn on keep-connected mode and time a run of commands, so the
# difference between held and on-demand is a number rather than a
# feeling.
$iqbotHost = if ($env:IQBOT_HOST) { $env:IQBOT_HOST.Trim() } else { "iqbot.domain.local" }
$base = "http://$iqbotHost"

function Hit($p, $t = 40) {
  try { return (Invoke-WebRequest -Uri ($base + $p) -TimeoutSec $t -UseBasicParsing).Content }
  catch { return ("failed: " + $_.Exception.Message) }
}

Write-Output ("keep on:  " + (Hit "/api/linkmode?keep=1" 20))

Write-Output "waiting for it to take the link..."
foreach ($i in 1..15) {
  $s = Hit "/api/state" 20
  if ($s -match '"linked":true') { Write-Output ("  linked after ~" + ($i * 2) + "s"); break }
  Start-Sleep -Seconds 2
}

Write-Output ""
Write-Output "six commands, held link:"
foreach ($i in 1..6) {
  $t0 = Get-Date
  $r = Hit "/api/cmd?a=reg&m=2&r=9&n=1" 30
  $ms = [int]((Get-Date) - $t0).TotalMilliseconds
  Write-Output ("  " + $ms.ToString().PadLeft(6) + " ms   " + $r)
  Start-Sleep -Milliseconds 700
}

$s = Hit "/api/state" 20
foreach ($k in 'keep', 'linked', 'releases', 'drops', 'uptime') {
  if ($s -match ('"' + $k + '":"?([^",}]*)"?')) {
    Write-Output ("  " + $k.PadRight(9) + " = " + $matches[1])
  }
}
