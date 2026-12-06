# Find the bridge: it is either on the LAN (station mode) or serving its
# own access point. Print whichever answers, with its state JSON.
$iqbotHost = if ($env:IQBOT_HOST) { $env:IQBOT_HOST.Trim() } else { "iqbot.domain.local" }
$targets = @("http://$iqbotHost", "http://iqbot.local",
             "http://192.168.4.1")

foreach ($t in $targets) {
  try {
    $r = Invoke-WebRequest -Uri ($t + "/api/state") -TimeoutSec 6 -UseBasicParsing
    Write-Output ("REACHABLE  " + $t)
    Write-Output $r.Content
    exit 0
  } catch {
    Write-Output ("no answer   " + $t + "   (" + $_.Exception.Message + ")")
  }
}
Write-Output "The bridge did not answer on either address."
exit 1
