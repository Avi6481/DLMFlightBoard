@echo off
rem Restarts the flight board with the debug overlay. Press Esc to close it; the normal board comes back within a minute.
set "BOARD=%LOCALAPPDATA%\DLMFlightBoard"
taskkill /IM DLMFlightBoard.exe /F >nul 2>&1
timeout /t 2 /nobreak >nul
start "" /D "%BOARD%" "%BOARD%\DLMFlightBoard.exe" --debug
