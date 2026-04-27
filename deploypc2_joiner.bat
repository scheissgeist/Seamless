@echo off
REM Deploy the joiner payload to PC2's DS2 Game folder via SMB.
REM Reads PC2_GAME_SHARE / PC2_USER / PC2_PASS from local.env.bat.
REM
REM If DS2 is running on PC2, dinput8.dll will be locked and the copy
REM will fail. Close DS2 on PC2 first (or use launchpc2.bat / killpc2.bat).
REM
REM Output is tee'd to deploypc2_joiner_out.txt for post-hoc inspection.

REM No setlocal — see deploylocal_host.bat. Cmd parser bugs out re-loading
REM local.env.bat under nested setlocal due to \\ in PC2_GAME_SHARE.
set "ROOT=%~dp0"

if not defined PC2_GAME_SHARE call "%ROOT%local.env.bat"

if defined PC2_GAME_SHARE goto env_ok
echo [deploypc2_joiner] Missing local.env.bat. Copy local.env.example.bat and fill it in.
exit /b 1
:env_ok

set "SRC=%ROOT%dist\joiner"
set "LOG=%ROOT%deploypc2_joiner_out.txt"

echo ================================================ > "%LOG%"
echo DS2 Seamless Co-op - Deploy to PC2 (JOINER) >> "%LOG%"
echo %DATE% %TIME% >> "%LOG%"
echo ================================================ >> "%LOG%"

REM --- Verify source files exist on THIS machine first ---
for %%F in (dinput8.dll ds2_seamless_coop.ini ds2_server_public.key JoinGame.bat) do (
    if not exist "%SRC%\%%F" (
        echo ERROR: Missing source file: %SRC%\%%F >> "%LOG%"
        type "%LOG%"
        exit /b 1
    )
)

REM --- Mount ---
net use Z: "%PC2_GAME_SHARE%" /user:%PC2_USER% %PC2_PASS% /persistent:no >> "%LOG%" 2>&1
echo net use result: %ERRORLEVEL% >> "%LOG%"
if %ERRORLEVEL% NEQ 0 (
    echo Mount failed. Is PC2 awake and sharing that folder? >> "%LOG%"
    type "%LOG%"
    exit /b 1
)

REM --- Copy the four joiner files ---
copy /Y "%SRC%\dinput8.dll"             "Z:\dinput8.dll"             >> "%LOG%" 2>&1
set "R1=%ERRORLEVEL%"
copy /Y "%SRC%\ds2_seamless_coop.ini"   "Z:\ds2_seamless_coop.ini"   >> "%LOG%" 2>&1
set "R2=%ERRORLEVEL%"
copy /Y "%SRC%\ds2_server_public.key"   "Z:\ds2_server_public.key"   >> "%LOG%" 2>&1
set "R3=%ERRORLEVEL%"
copy /Y "%SRC%\JoinGame.bat"            "Z:\JoinGame.bat"            >> "%LOG%" 2>&1
set "R4=%ERRORLEVEL%"

echo copy results: dll=%R1% ini=%R2% key=%R3% bat=%R4% >> "%LOG%"

REM --- Unmount ---
net use Z: /delete /y >> "%LOG%" 2>&1

type "%LOG%"

if "%R1%%R2%%R3%%R4%"=="0000" (
    echo.
    echo PC2 joiner deploy succeeded.
    exit /b 0
) else (
    echo.
    echo PC2 joiner deploy FAILED. Is DS2 running on PC2?
    exit /b 1
)
