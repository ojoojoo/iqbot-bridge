@echo off
rem Serve the preview page on the LAN so it can be opened on the iPhone
rem before any ESP32 hardware exists. Nothing here talks to a robot.
rem Close this window to stop the server.

cd /d "%~dp0"
python make_preview.py || exit /b 1

echo.
echo Open this on the phone, same Wi-Fi as this PC:
for /f "tokens=2 delims=:" %%a in ('ipconfig ^| findstr /c:"IPv4"') do (
  for /f "tokens=1" %%b in ("%%a") do echo    http://%%b:8800/preview.html
)
echo.
echo On the PC:  http://localhost:8800/preview.html
echo Ctrl-C or close this window to stop.
echo.

python -m http.server 8800
