@echo off
REM Mount PC2's DS2 Game folder as drive Z: for sanity check.
REM Reads PC2_GAME_SHARE / PC2_USER / PC2_PASS from local.env.bat.
REM
REM If this fails with error 5 (access denied), the user isn't admin on
REM PC2 — either make it one, or fall back to creating an explicit share
REM for the DS2 Game folder.
REM
REM To unmount manually: net use Z: /delete /y

setlocal
set "ROOT=%~dp0"
set "LOCAL_ENV=%ROOT%local.env.bat"

if not exist "%LOCAL_ENV%" (
    echo [mappc2] Missing local.env.bat. Copy local.env.example.bat and fill it in.
    exit /b 1
)
call "%LOCAL_ENV%"

echo Mounting: %PC2_GAME_SHARE%
net use Z: "%PC2_GAME_SHARE%" /user:%PC2_USER% %PC2_PASS% /persistent:no
echo net use result: %ERRORLEVEL%

if %ERRORLEVEL% EQU 0 (
    echo.
    echo Mount OK. DS2 Game folder contents:
    dir Z:\dinput8.dll Z:\DarkSoulsII.exe 2>nul
)
