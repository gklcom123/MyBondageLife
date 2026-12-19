@echo off
setlocal
where pwsh >nul 2>nul
if errorlevel 1 (
    echo Install PowerShell 7.2 or later, then open GetPublicIP.bat again.
    pause
    exit /b 1
)
pwsh -NoLogo -NoProfile -Command "foreach ($url in @('https://ipv4.icanhazip.com/', 'https://api.ipify.org/')) { try { $value = (Invoke-RestMethod -Uri $url -NoProxy -TimeoutSec 8 -ErrorAction Stop).ToString().Trim(); $ip = $null; if ([Net.IPAddress]::TryParse($value, [ref]$ip) -and $ip.AddressFamily -eq [Net.Sockets.AddressFamily]::InterNetwork -and $ip.ToString() -eq $value) { Write-Output ('Public IPv4 (outbound): ' + $value); exit 0 } } catch {} }; Write-Output 'Could not look up the public IPv4. Check outbound HTTPS access and try again.'; exit 1"
set "MBL_IP_EXIT=%ERRORLEVEL%"
pause
exit /b %MBL_IP_EXIT%
