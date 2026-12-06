@echo off
rem Flash the bridge firmware to a plain ESP32-WROOM-32 over USB.
rem   flash.bat COM20
rem
rem Once a build with OTA support is on the board, use ota.ps1 instead -
rem USB is only needed for the very first flash, or if the partition
rem table changes. Disconnect any external power from the board before
rem plugging USB in: on these DevKits the USB 5V and the 5V pin are the
rem same net, so two supplies would be fighting each other.
rem
rem If the upload stalls at "Connecting....", hold BOOT, tap EN/RST,
rem then release BOOT.

setlocal
set HERE=%~dp0

if "%~1"=="" (
  echo Usage: flash.bat COMxx
  echo.
  echo Ports present right now:
  powershell -NoProfile -Command "[System.IO.Ports.SerialPort]::GetPortNames()"
  exit /b 1
)

if "%ARDUINO_CLI%"=="" set ARDUINO_CLI=%ProgramFiles%\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe
if "%ARDUINO_CFG%"=="" set ARDUINO_CFG=%USERPROFILE%\.arduinoIDE\arduino-cli.yaml

if not exist "%ARDUINO_CLI%" (
  echo arduino-cli not found at:
  echo   %ARDUINO_CLI%
  echo Set ARDUINO_CLI to its location and try again.
  exit /b 1
)

set FQBN=esp32:esp32:esp32:PartitionScheme=no_fs

echo Building and uploading to %~1 ...
"%ARDUINO_CLI%" compile --config-file "%ARDUINO_CFG%" --fqbn %FQBN% --upload --port %~1 "%HERE%IqbotBridge"
if errorlevel 1 (
  echo.
  echo Upload failed. Check the port, and that the board is a plain ESP32
  echo -WROOM-32: an S2/S3/C3/C6/H2 cannot do Bluetooth Classic and the
  echo build will refuse with a message saying so.
  exit /b 1
)

echo.
echo Done. Watch it come up with:
echo   "%ARDUINO_CLI%" monitor --config-file "%ARDUINO_CFG%" --port %~1 --config baudrate=115200
