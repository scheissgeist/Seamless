@echo off
REM Drop agent.kill sentinel — the remote agent self-terminates so a
REM newer agent build can be started in its place. Restart of the agent
REM still requires running Startup\SeamlessRemoteAgent.vbs once on PC2
REM (one click, or relogin).

setlocal
set "ROOT=%~dp0"
set "LOCAL_ENV=%ROOT%local.env.bat"

if not exist "%LOCAL_ENV%" (
    echo [killagentpc2] Missing local.env.bat
    exit /b 1
)
call "%LOCAL_ENV%"

net use Z: /delete /y >nul 2>&1
net use Z: "%PC2_GAME_SHARE%" /user:%PC2_USER% %PC2_PASS% /persistent:no >nul
if errorlevel 1 (
    echo [killagentpc2] Failed to mount %PC2_GAME_SHARE%
    exit /b 1
)

type nul > "Z:\agent.kill"
set "WRITE_RESULT=%ERRORLEVEL%"
net use Z: /delete /y >nul 2>&1

if not "%WRITE_RESULT%"=="0" (
    echo [killagentpc2] Failed to write agent.kill sentinel
    exit /b 1
)

echo [killagentpc2] Wrote PC2 agent.kill sentinel
