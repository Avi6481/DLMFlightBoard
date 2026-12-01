@echo off
rem Closes the board, pulls the latest build and starts it again.
cd /d "%~dp0"
taskkill /IM DLMFlightBoard.exe /F >nul 2>&1
timeout /t 2 /nobreak >nul
git pull --ff-only
start "" DLMFlightBoard.exe
