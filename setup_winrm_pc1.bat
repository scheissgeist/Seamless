@echo off
REM ONE-TIME SETUP on PC1 (this machine).
REM Adds PC2's hostname to PC1's WinRM TrustedHosts list.
REM REQUIRES ADMIN. Right-click -> Run as administrator.

setlocal
set "ROOT=%~dp0"
set "LOCAL_ENV=%ROOT%local.env.bat"
set "LOG=%ROOT%setup_winrm_pc1_out.txt"

REM Tee everything to a log file so we can see what happened even if
REM the window closes too fast.
echo ================================================ > "%LOG%"
echo setup_winrm_pc1.bat run at %DATE% %TIME%        >> "%LOG%"
echo ================================================ >> "%LOG%"

if not exist "%LOCAL_ENV%" (
    echo [setup_winrm_pc1] Missing local.env.bat | tee
    echo [setup_winrm_pc1] Missing local.env.bat >> "%LOG%"
    pause
    exit /b 1
)
call "%LOCAL_ENV%"
echo PC2_HOST=%PC2_HOST% >> "%LOG%"

net session >nul 2>&1
if errorlevel 1 (
    echo [setup_winrm_pc1] NOT ADMIN -- right-click and pick "Run as administrator" >> "%LOG%"
    echo [setup_winrm_pc1] NOT ADMIN -- right-click and pick "Run as administrator"
    type "%LOG%"
    pause
    exit /b 1
)
echo Admin check OK >> "%LOG%"

winrm quickconfig -quiet -force >> "%LOG%" 2>&1
if errorlevel 1 (
    echo [setup_winrm_pc1] winrm quickconfig failed -- see %LOG% >> "%LOG%"
    type "%LOG%"
    pause
    exit /b 1
)
echo winrm quickconfig OK >> "%LOG%"

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$target = $env:PC2_HOST; " ^
  "$current = (Get-Item WSMan:\localhost\Client\TrustedHosts -ErrorAction SilentlyContinue).Value; " ^
  "if (-not $current) { $current = '' }; " ^
  "$entries = @($current -split ',' | Where-Object { $_ -ne '' } | ForEach-Object { $_.Trim() }); " ^
  "if ($entries -contains $target) { Write-Host ('[setup_winrm_pc1] ' + $target + ' already in TrustedHosts: ' + $current); exit 0 }; " ^
  "$entries += $target; " ^
  "$new = ($entries -join ','); " ^
  "Set-Item WSMan:\localhost\Client\TrustedHosts -Value $new -Force; " ^
  "Write-Host ('[setup_winrm_pc1] TrustedHosts now: ' + $new); " ^
  "exit 0" >> "%LOG%" 2>&1

if errorlevel 1 (
    echo [setup_winrm_pc1] PowerShell TrustedHosts step failed >> "%LOG%"
    type "%LOG%"
    pause
    exit /b 1
)

echo. >> "%LOG%"
echo Done. >> "%LOG%"
type "%LOG%"
echo.
echo Press any key to close this window.
pause
exit /b 0
