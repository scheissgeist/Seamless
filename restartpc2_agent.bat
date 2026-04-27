@echo off
REM Hot-swap the remote agent on PC2 after an agent code change.
REM 1. Push latest agent VBS to PC2 game folder + Startup
REM 2. Kill all wscript.exe processes on PC2 via WinRM
REM 3. Start the new agent on PC2 via WinRM
REM
REM Requires WinRM setup: run setup_winrm_pc1.bat (here) and
REM Base/setup_winrm_pc2.ps1 (on PC2) once.

setlocal
set "ROOT=%~dp0"
set "LOCAL_ENV=%ROOT%local.env.bat"

if not exist "%LOCAL_ENV%" (
    echo [restartpc2_agent] Missing local.env.bat
    exit /b 1
)
call "%LOCAL_ENV%"

set "AGENT_SRC=%ROOT%Base\SeamlessRemoteAgent.vbs"
set "PC2_USERS_SHARE=\\%PC2_HOST%\Users"

REM --- Push latest agent VBS to game folder ---
net use Z: /delete /y >nul 2>&1
net use Z: "%PC2_GAME_SHARE%" /user:%PC2_USER% %PC2_PASS% /persistent:no >nul
if errorlevel 1 (
    echo [restartpc2_agent] Failed to mount %PC2_GAME_SHARE%
    exit /b 1
)
copy /Y "%AGENT_SRC%" "Z:\SeamlessRemoteAgent.vbs" >nul
set "R1=%ERRORLEVEL%"
net use Z: /delete /y >nul 2>&1
if not "%R1%"=="0" (
    echo [restartpc2_agent] Failed to push agent VBS to game folder
    exit /b 1
)

REM --- Push to Startup folder too ---
net use U: /delete /y >nul 2>&1
net use U: "%PC2_USERS_SHARE%" /user:%PC2_USER% %PC2_PASS% /persistent:no >nul
if errorlevel 1 (
    echo [restartpc2_agent] Warning: could not mount %PC2_USERS_SHARE% to refresh Startup copy
) else (
    copy /Y "%AGENT_SRC%" "U:\%PC2_USER%\AppData\Roaming\Microsoft\Windows\Start Menu\Programs\Startup\SeamlessRemoteAgent.vbs" >nul 2>&1
    net use U: /delete /y >nul 2>&1
)

REM --- Kill old agent + start new agent via WinRM Scheduled Task ---
REM A direct Start-Process from inside WinRM dies when the session ends
REM (process inherits the remote-host job lifetime). Using a Scheduled
REM Task as a one-shot trigger detaches the process so it survives.
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$secure = ConvertTo-SecureString $env:PC2_PASS -AsPlainText -Force; " ^
  "$cred = New-Object PSCredential($env:PC2_USER, $secure); " ^
  "try { " ^
  "  $session = New-PSSession -ComputerName $env:PC2_HOST -Credential $cred -Authentication Negotiate -ErrorAction Stop; " ^
  "  Invoke-Command -Session $session -ScriptBlock { Get-Process -Name wscript -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue }; " ^
  "  Start-Sleep -Milliseconds 500; " ^
  "  Invoke-Command -Session $session -ScriptBlock { " ^
  "    $vbs = 'C:\Program Files (x86)\Steam\steamapps\common\Dark Souls II Scholar of the First Sin\Game\SeamlessRemoteAgent.vbs'; " ^
  "    if (-not (Test-Path $vbs)) { Write-Output 'AGENT_VBS_MISSING'; return }; " ^
  "    Unregister-ScheduledTask -TaskName SeamlessAgentLaunch -Confirm:$false -ErrorAction SilentlyContinue; " ^
  "    $action = New-ScheduledTaskAction -Execute 'wscript.exe' -Argument ('\"' + $vbs + '\"'); " ^
  "    $trigger = New-ScheduledTaskTrigger -AtLogOn; " ^
  "    $principal = New-ScheduledTaskPrincipal -UserId $env:USERNAME -LogonType Interactive -RunLevel Limited; " ^
  "    $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero); " ^
  "    Register-ScheduledTask -TaskName SeamlessAgentLaunch -Action $action -Trigger $trigger -Principal $principal -Settings $settings -Force | Out-Null; " ^
  "    Start-ScheduledTask -TaskName SeamlessAgentLaunch " ^
  "  }; " ^
  "  Remove-PSSession $session; " ^
  "  Write-Output '[restartpc2_agent] OK' " ^
  "} catch { " ^
  "  Write-Output ('[restartpc2_agent] WinRM FAILED: ' + $_.Exception.Message); " ^
  "  Write-Output 'Run setup_winrm_pc1.bat (admin) and Base/setup_winrm_pc2.ps1 (on PC2, admin) first.'; " ^
  "  exit 1 " ^
  "}"

if errorlevel 1 (
    exit /b 1
)
exit /b 0
