@echo off
rem Build the bridge firmware for a plain ESP32-WROOM-32.
rem
rem Partition scheme no_fs = "No FS 4MB (2MB APP x2)": two app slots of
rem 0x1F0000 (2,031,616) bytes, which is what makes over-the-air updates
rem possible, and no filesystem, which we never used - the page lives in
rem PROGMEM and the settings in NVS. The default layout is far too small
rem for Bluedroid plus the web server; huge_app fits but has no second
rem app slot, so OTA is impossible there.
rem
rem Set ARDUINO_CLI if the IDE is installed somewhere else.

setlocal
set HERE=%~dp0

if "%ARDUINO_CLI%"=="" set ARDUINO_CLI=%ProgramFiles%\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe
if "%ARDUINO_CFG%"=="" set ARDUINO_CFG=%USERPROFILE%\.arduinoIDE\arduino-cli.yaml

if not exist "%ARDUINO_CLI%" (
  echo arduino-cli not found at:
  echo   %ARDUINO_CLI%
  echo Set ARDUINO_CLI to its location and try again.
  exit /b 1
)

set FQBN=esp32:esp32:esp32:PartitionScheme=no_fs

"%ARDUINO_CLI%" compile --config-file "%ARDUINO_CFG%" --fqbn %FQBN% --warnings default "%HERE%IqbotBridge" %*
exit /b %ERRORLEVEL%
