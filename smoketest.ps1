# Fire a command at the bridge without connecting first. If requireLink()
# works, the bridge re-opens the Bluetooth link by itself and the command
# succeeds; nobody has to find the Connect button.
$base = "http://192.168.4.1"

function Hit($path, $timeout = 40) {
  try {
    $r = Invoke-WebRequest -Uri ($base + $path) -TimeoutSec $timeout -UseBasicParsing
    return $r.Content
  } catch {
    return ("FAILED: " + $_.Exception.Message)
  }
}

Write-Output "--- state before any command ---"
Write-Output (Hit "/api/state" 10)

Write-Output ""
Write-Output "--- /api/sensors  (should auto-reconnect) ---"
$t0 = Get-Date
Write-Output (Hit "/api/sensors" 45)
Write-Output ("took " + [int]((Get-Date) - $t0).TotalSeconds + " s")

Write-Output ""
Write-Output "--- state after ---"
Write-Output (Hit "/api/state" 10)

Write-Output ""
Write-Output "--- say 'Hi, I'm I-Droid' and go green ---"
Write-Output (Hit "/api/cmd?a=led&m=136&mode=on" 20)
Start-Sleep -Milliseconds 400
Write-Output (Hit "/api/cmd?a=phrase&i=19" 20)
