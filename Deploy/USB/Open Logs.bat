@echo off
rem Opens the board's log folder.
set "BOARD=%LOCALAPPDATA%\DLMFlightBoard"
if not exist "%BOARD%\logs" (echo No logs yet in %BOARD%\logs & pause & exit /b)
start "" explorer "%BOARD%\logs"
