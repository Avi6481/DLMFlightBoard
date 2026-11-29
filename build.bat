@echo off
setlocal
rem Builds DLMFlightBoard.exe with the MSVC compiler from Visual Studio 2022/2026.
rem   build.bat              -> builds into .\build
rem   build.bat D:\dlmbuild  -> builds into another folder (handy if this path is very long)

set "SRC=%~dp0."
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%~dp0build"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo Visual Studio Installer not found. Install Visual Studio with "Desktop development with C++".
    exit /b 1
)
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (
    echo No Visual Studio install with the C++ tools was found.
    exit /b 1
)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1

rem Prefer the CMake + Ninja that ship with Visual Studio; fall back to NMake.
set "VSCMAKE=%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake"
set "CMAKE=cmake"
if exist "%VSCMAKE%\CMake\bin\cmake.exe" set "CMAKE=%VSCMAKE%\CMake\bin\cmake.exe"
set "GEN=NMake Makefiles"
if exist "%VSCMAKE%\Ninja\ninja.exe" (
    set "GEN=Ninja"
    set "PATH=%VSCMAKE%\Ninja;%PATH%"
)

"%CMAKE%" -S "%SRC%" -B "%OUT%" -G "%GEN%" -DCMAKE_BUILD_TYPE=Release || exit /b 1
"%CMAKE%" --build "%OUT%" || exit /b 1

echo.
echo Built: %OUT%\DLMFlightBoard.exe
