# Open the board's serial port, pulse a reset, and print whatever it says.
#   powershell -NoProfile -File read_serial.ps1 COM21 15
param(
  [string]$Port = "COM21",
  [int]$Seconds = 15
)

$sp = New-Object System.IO.Ports.SerialPort $Port, 115200, ([System.IO.Ports.Parity]::None), 8, ([System.IO.Ports.StopBits]::One)
$sp.ReadTimeout = 500
$sp.Open()

# The DevKit auto-reset circuit: RTS drives EN through a transistor, so
# pulsing it restarts the board and we catch the boot banner.
$sp.DtrEnable = $false
$sp.RtsEnable = $true
Start-Sleep -Milliseconds 250
$sp.RtsEnable = $false

$deadline = (Get-Date).AddSeconds($Seconds)
while ((Get-Date) -lt $deadline) {
  try {
    $line = $sp.ReadLine()
    Write-Output $line.TrimEnd()
  } catch [TimeoutException] {
    Start-Sleep -Milliseconds 50
  }
}

$sp.Close()
Write-Output "--- end of capture ---"
