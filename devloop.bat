@echo off
REM Marvel-style two-PC dev cycle.
REM   devloop.bat              -> kill -> deploy -> launch
REM   devloop.bat build        -> kill -> build  -> deploy -> launch
REM   devloop.bat nolaunch     -> skip launch step
REM   devloop.bat build nolaunch
REM
REM Reads PC1_GAME_DIR / PC2_GAME_SHARE / PC2_USER / PC2_PASS / PC2_HOST
REM from local.env.bat. Requires WinRM setup (one-time) for the PC2 kill
REM and agent restart.

setlocal
set "ROOT=%~dp0"
set "LOCAL_ENV=%ROOT%local.env.bat"
set BUILD_DO=0
set LAUNCH_DO=1

if not exist "%LOCAL_ENV%" (
    echo [devloop] Missing local.env.bat
    exit /b 1
)
call "%LOCAL_ENV%"

:parse
if "%~1"=="" goto done_parse
if /I "%~1"=="build" (set BUILD_DO=1) else (
    if /I "%~1"=="nolaunch" (set LAUNCH_DO=0) else (
        echo [devloop] unknown arg: %~1
        exit /b 2
    )
)
shift
goto parse
:done_parse

echo [devloop] start build=%BUILD_DO% launch=%LAUNCH_DO%

REM --- Kill local DS2 ---
taskkill /F /IM DarkSoulsII.exe >nul 2>&1
if errorlevel 1 (
    echo [devloop] PC1 DarkSoulsII not running
) else (
    echo [devloop] PC1 DarkSoulsII killed
)

REM --- Kill PC2 DS2 via sentinel ---
call "%ROOT%killpc2.bat" >nul 2>&1
echo [devloop] PC2 DarkSoulsII kill sentinel sent

REM --- Wait for DLL file lock to release (Steam may relaunch briefly) ---
echo [devloop] waiting for DLL lock to clear...
ping -n 4 127.0.0.1 >nul

REM --- Build if requested ---
if %BUILD_DO%==1 (
    call "%ROOT%build.bat"
    if errorlevel 1 (
        echo [devloop] BUILD FAILED
        exit /b 1
    )
)

REM --- Deploy host (PC1) ---
call "%ROOT%deploylocal_host.bat"
if errorlevel 1 (
    echo [devloop] PC1 host deploy FAILED
    exit /b 1
)

REM --- Deploy joiner (PC2) ---
call "%ROOT%deploypc2_joiner.bat" >nul
if errorlevel 1 (
    echo [devloop] PC2 joiner deploy FAILED
    exit /b 1
)

REM --- Truncate logs on both PCs ---
type nul > "%PC1_GAME_DIR%\ds2_seamless_coop.log" 2>nul
net use Z: /delete /y >nul 2>&1
net use Z: "%PC2_GAME_SHARE%" /user:%PC2_USER% %PC2_PASS% /persistent:no >nul 2>&1
if not errorlevel 1 (
    type nul > "Z:\ds2_seamless_coop.log" 2>nul
    net use Z: /delete /y >nul 2>&1
)
echo [devloop] logs truncated on both PCs

REM --- Optionally launch both ---
if %LAUNCH_DO%==1 (
    REM A client key that doesn't match the server keypair fails login as the generic
    REM "DARK SOULS II service is not available" popup, which reads as dead Bandai servers.
    REM That cost a full session on 2026-04-06. StartServer.bat gates on this; devloop must too.
    call "%ROOT%dist\host\verify_keys.bat"
    if errorlevel 1 (
        echo [devloop] RSA key verification FAILED - not starting server
        exit /b 1
    )

    REM PC1 host: start the server first, then DS2.
    echo [devloop] starting PC1 server...
    powershell -NoProfile -Command "Get-Process -Name Server -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep -Milliseconds 500; Start-Process -FilePath '%ROOT%dist\host\Server\Server.exe' -WorkingDirectory '%ROOT%dist\host\Server' -WindowStyle Hidden"

    echo [devloop] launching PC1 DS2...
    start "" "steam://rungameid/335300"

    REM PC2 joiner: agent picks up the launch sentinel.
    call "%ROOT%launchpc2.bat"
    if errorlevel 1 (
        echo [devloop] PC2 launch FAILED
        exit /b 1
    )
    echo [devloop] launch requests sent to both PCs

    REM "Requests sent" is not "the mod loaded". Both launches are fire-and-forget
    REM Steam URIs, and the PC2 agent silently ignores a launch it thinks is stale,
    REM so without this the loop reported success for a cycle where nothing started.
    REM Wait for the mod's own completion banner to appear in each log.
    call "%ROOT%verify_launch.bat"
    if errorlevel 1 (
        echo [devloop] LAUNCH VERIFICATION FAILED - see above
        exit /b 1
    )
) else (
    echo [devloop] nolaunch set, skipping launch
)

echo [devloop] done
exit /b 0
