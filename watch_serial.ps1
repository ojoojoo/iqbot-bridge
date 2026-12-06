# Read the board's serial output WITHOUT pulsing reset, so a panic or a
# boot loop is visible rather than wiped away.
param([string]$Port = "COM21", [int]$Seconds = 15)

$sp = New-Object System.IO.Ports.SerialPort $Port, 115200, ([System.IO.Ports.Parity]::None), 8, ([System.IO.Ports.StopBits]::One)
$sp.ReadTimeout = 400
$sp.DtrEnable = $false
$sp.RtsEnable = $false
$sp.Open()

$deadline = (Get-Date).AddSeconds($Seconds)
while ((Get-Date) -lt $deadline) {
  try { Write-Output ($sp.ReadLine().TrimEnd()) }
  catch [TimeoutException] { Start-Sleep -Milliseconds 40 }
}
$sp.Close()
Write-Output "--- end ---"
