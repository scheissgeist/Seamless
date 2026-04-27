@echo off
REM One-time install of SeamlessRemoteAgent.vbs on PC2.
REM Drops the agent into the DS2 Game folder AND the user's Startup folder
REM so it auto-starts on login.
REM
REM Reads PC2_GAME_SHARE / PC2_USER / PC2_PASS from local.env.bat.
REM
REM After this runs once, the agent on PC2 will be ready to react to
REM ds2.launch / ds2.kill sentinel files dropped into the Game folder.

setlocal
set "ROOT=%~dp0"
set "LOCAL_ENV=%ROOT%local.env.bat"

if not exist "%LOCAL_ENV%" (
    echo [installpc2_agent] Missing local.env.bat. Copy local.env.example.bat and fill it in.
    exit /b 1
)
call "%LOCAL_ENV%"

set "AGENT_SRC=%ROOT%Base\SeamlessRemoteAgent.vbs"
set "PC2_USERS_SHARE=\\%PC2_HOST%\Users"

if not exist "%AGENT_SRC%" (
    echo [installpc2_agent] Missing %AGENT_SRC%
    exit /b 1
)

REM --- Mount game share ---
net use Z: /delete /y >nul 2>&1
net use Z: "%PC2_GAME_SHARE%" /user:%PC2_USER% %PC2_PASS% /persistent:no
if errorlevel 1 (
    echo [installpc2_agent] Failed to mount %PC2_GAME_SHARE%
    exit /b 1
)

copy /Y "%AGENT_SRC%" "Z:\SeamlessRemoteAgent.vbs"
set "R1=%ERRORLEVEL%"
if exist "%ROOT%Base\setup_winrm_pc2.ps1" copy /Y "%ROOT%Base\setup_winrm_pc2.ps1" "Z:\setup_winrm_pc2.ps1" >nul 2>&1
net use Z: /delete /y >nul 2>&1

if not "%R1%"=="0" (
    echo [installpc2_agent] Failed to copy agent to game folder
    exit /b 1
)

REM --- Mount Users share for Startup folder ---
net use U: /delete /y >nul 2>&1
net use U: "%PC2_USERS_SHARE%" /user:%PC2_USER% %PC2_PASS% /persistent:no
if errorlevel 1 (
    echo [installpc2_agent] Mounted game share OK but failed to mount %PC2_USERS_SHARE%.
    echo Either grant access to \\%PC2_HOST%\Users, or manually add a Startup
    echo shortcut on PC2 pointing at "Z:\SeamlessRemoteAgent.vbs".
    exit /b 1
)

set "STARTUP=U:\%PC2_USER%\AppData\Roaming\Microsoft\Windows\Start Menu\Programs\Startup"
if not exist "%STARTUP%" (
    echo [installpc2_agent] Startup folder not found at %STARTUP%
    echo PC2_USER may not match the Windows profile name.
    net use U: /delete /y >nul 2>&1
    exit /b 1
)

copy /Y "%AGENT_SRC%" "%STARTUP%\SeamlessRemoteAgent.vbs"
set "R2=%ERRORLEVEL%"
net use U: /delete /y >nul 2>&1

if not "%R2%"=="0" (
    echo [installpc2_agent] Failed to copy agent to Startup folder
    exit /b 1
)

echo.
echo Agent installed.
echo.
echo NEXT (one-time per PC2 install):
echo   1. On PC2 (this is the test machine): run setup_winrm_pc2.ps1
echo      (now sitting at the root of the DS2 Game folder) as admin.
echo   2. On PC1 (this machine): run setup_winrm_pc1.bat as admin.
echo   3. Reboot PC2 or run Startup\SeamlessRemoteAgent.vbs once to
echo      start the agent.
echo.
echo After WinRM is set up: restartpc2_agent.bat hot-swaps the agent
echo with no PC2 input needed.
exit /b 0
