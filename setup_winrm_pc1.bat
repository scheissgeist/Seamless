@echo off
REM ONE-TIME SETUP on PC1 (this machine).
REM Adds PC2's hostname to PC1's WinRM TrustedHosts list so we can
REM remotely manage processes on PC2 (start/stop the agent, kill stuck
REM game processes) without WinRM cert validation.
REM
REM REQUIRES ADMIN. Right-click -> Run as administrator.
REM
REM This is a real reduction in PC1's auth posture: any compromise of
REM the trusted host can spoof Kerberos-less auth back to PC1. Only run
REM this on a closed LAN with machines you trust.

setlocal
set "ROOT=%~dp0"
set "LOCAL_ENV=%ROOT%local.env.bat"

if not exist "%LOCAL_ENV%" (
    echo [setup_winrm_pc1] Missing local.env.bat
    exit /b 1
)
call "%LOCAL_ENV%"

net session >nul 2>&1
if errorlevel 1 (
    echo [setup_winrm_pc1] Must run as administrator. Right-click -^> Run as administrator.
    exit /b 1
)

REM --- Make sure WinRM is configured on this side ---
winrm quickconfig -quiet -force
if errorlevel 1 (
    echo [setup_winrm_pc1] winrm quickconfig failed
    exit /b 1
)

REM --- Read existing TrustedHosts ---
for /f "tokens=2 delims==" %%A in ('winrm get winrm/config/client ^| findstr /R /C:"TrustedHosts"') do set "EXISTING=%%A"
set "EXISTING=%EXISTING: =%"

if defined EXISTING (
    echo %EXISTING% | findstr /I /C:"%PC2_HOST%" >nul
    if not errorlevel 1 (
        echo [setup_winrm_pc1] %PC2_HOST% already in TrustedHosts: %EXISTING%
        exit /b 0
    )
    set "NEW=%EXISTING%,%PC2_HOST%"
) else (
    set "NEW=%PC2_HOST%"
)

powershell -NoProfile -Command "Set-Item WSMan:\localhost\Client\TrustedHosts -Value '%NEW%' -Force"
if errorlevel 1 (
    echo [setup_winrm_pc1] Failed to set TrustedHosts
    exit /b 1
)

echo.
echo [setup_winrm_pc1] TrustedHosts now: %NEW%
echo Next: run setup_winrm_pc2.ps1 ON PC2 (deploy via SMB or copy manually)
exit /b 0
