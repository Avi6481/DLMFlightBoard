@echo off
rem Restarts the flight board normally.
set "BOARD=%LOCALAPPDATA%\DLMFlightBoard"
taskkill /IM DLMFlightBoard.exe /F >nul 2>&1
timeout /t 2 /nobreak >nul
start "" /D "%BOARD%" "%BOARD%\DLMFlightBoard.exe"
