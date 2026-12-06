# Full check: on the LAN by name, Wi-Fi scan works, and the robot link
# comes up through the new two-phase radio start without killing Wi-Fi.
$iqbotHost = if ($env:IQBOT_HOST) { $env:IQBOT_HOST.Trim() } else { "iqbot.domain.local" }
$base = "http://$iqbotHost"

function Hit($p, $t = 30) {
  try { return (Invoke-WebRequest -Uri ($base + $p) -TimeoutSec $t -UseBasicParsing).Content }
  catch { return ("FAILED: " + $_.Exception.Message) }
}
function Field($j, $k) {
  if ($j -match ('"' + $k + '":"?([^",}]*)"?')) { return $matches[1] }
  return "?"
}

Write-Output "=== waiting for it to come back ==="
$s = ""
foreach ($i in 1..25) {
  $s = Hit "/api/state" 5
  if ($s -notlike "FAILED*") { Write-Output ("  up after " + ($i * 3) + "s"); break }
  Start-Sleep -Seconds 3
}
if ($s -like "FAILED*") { Write-Output $s; exit 1 }

Write-Output ("  sta=" + (Field $s "sta") + "  ip=" + (Field $s "ip") +
              "  ssid=" + (Field $s "ssid") + "  heap=" + (Field $s "heap"))
Write-Output ("  ddns = " + (Field $s "ddns"))

Write-Output ""
Write-Output "=== robot link, two-phase ==="
foreach ($try in 1..6) {
  $r = Hit "/api/sensors" 45
  Write-Output ("  try " + $try + ": " + $r)
  if ($r -match '"ok":true') { break }
  Start-Sleep -Seconds 6
}

$s2 = Hit "/api/state" 15
Write-Output ("  linked=" + (Field $s2 "linked") + "  caps=" + (Field $s2 "caps") +
              "  heap=" + (Field $s2 "heap"))

Write-Output ""
Write-Output "=== still on the network after Bluetooth came up? ==="
Start-Sleep -Seconds 3
$s3 = Hit "/api/state" 15
if ($s3 -like "FAILED*") { Write-Output ("  LOST: " + $s3) }
else { Write-Output ("  still reachable, uptime " + (Field $s3 "uptime") + "s") }
