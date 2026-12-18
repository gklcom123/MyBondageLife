@echo off
setlocal
where pwsh >nul 2>nul
if errorlevel 1 (
    echo Install PowerShell 7.2 or later, then open StopServer.bat again.
    pause
    exit /b 1
)
pwsh -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0Start-DedicatedRoomDevice.ps1" -Stop %*
set "MBL_RUNNER_EXIT=%ERRORLEVEL%"
pause
exit /b %MBL_RUNNER_EXIT%
