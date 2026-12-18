@echo off
setlocal
where pwsh >nul 2>nul
if errorlevel 1 (
    echo Install PowerShell 7.2 or later, then open StartServer.bat again.
    pause
    exit /b 1
)
pwsh -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0Start-DedicatedRoomDevice.ps1" -ServerExecutable "%~dp0MyBondageLife\Binaries\Win64\MyBondageLifeServer.exe" %*
set "MBL_RUNNER_EXIT=%ERRORLEVEL%"
if not "%MBL_RUNNER_EXIT%"=="0" pause
exit /b %MBL_RUNNER_EXIT%
