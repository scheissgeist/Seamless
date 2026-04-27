@echo off
REM Drop ds2.kill sentinel on PC2's game share. The agent picks it up
REM and force-kills DarkSoulsII.exe.

setlocal
set "ROOT=%~dp0"
set "LOCAL_ENV=%ROOT%local.env.bat"

if not exist "%LOCAL_ENV%" (
    echo [killpc2] Missing local.env.bat
    exit /b 1
)
call "%LOCAL_ENV%"

net use Z: /delete /y >nul 2>&1
net use Z: "%PC2_GAME_SHARE%" /user:%PC2_USER% %PC2_PASS% /persistent:no >nul
if errorlevel 1 (
    echo [killpc2] Failed to mount %PC2_GAME_SHARE%
    exit /b 1
)

type nul > "Z:\ds2.kill"
set "WRITE_RESULT=%ERRORLEVEL%"
net use Z: /delete /y >nul 2>&1

if not "%WRITE_RESULT%"=="0" (
    echo [killpc2] Failed to write kill sentinel
    exit /b 1
)

echo [killpc2] Wrote PC2 kill sentinel
