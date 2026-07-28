@echo off
REM Wait until BOTH machines' logs show the mod finished initializing, or time out.
REM
REM devloop's launch step fires two Steam URIs and prints "launch requests sent".
REM Neither is a result: Steam can decline the URI, the PC2 agent silently drops a
REM launch sentinel it considers stale, and the DLL can fail to load with the game
REM still starting fine. This turns the loop's last step into a real PASS/FAIL so it
REM can be driven unattended.
REM
REM Usage: verify_launch.bat [timeout_seconds]   (default 120)
REM
REM DEPENDENCY: devloop truncates both logs immediately before launching, so a banner
REM found here can only be from the current run. Run this out of that order and the
REM banner from a PREVIOUS session is still sitting in the log -- which is exactly how
REM this reported "PC1 mod ready" during testing while the game was not running at all.
REM PC1 is therefore cross-checked against the live process; PC2 relies on truncation.

setlocal enabledelayedexpansion
set "ROOT=%~dp0"
if not defined PC1_GAME_DIR call "%ROOT%local.env.bat"

set "TIMEOUT_S=%~1"
if "%TIMEOUT_S%"=="" set "TIMEOUT_S=120"

REM Logged by SeamlessCoopMod::Initialize once every subsystem is up.
set "BANNER=MOD INITIALIZED SUCCESSFULLY"

set "PC1_LOG=%PC1_GAME_DIR%\ds2_seamless_coop.log"
set "PC1_OK="
set "PC2_OK="
set /a ELAPSED=0

echo [verify_launch] waiting up to %TIMEOUT_S%s for both mods to report ready...

:poll
if not defined PC1_OK (
    if exist "%PC1_LOG%" (
        findstr /C:"%BANNER%" "%PC1_LOG%" >nul 2>&1
        if not errorlevel 1 (
            REM Banner alone is not proof -- it survives in a log the game already exited
            REM from. Require the process to actually be alive too.
            tasklist /FI "IMAGENAME eq DarkSoulsII.exe" 2>nul | find /I "DarkSoulsII.exe" >nul
            if not errorlevel 1 (
                set "PC1_OK=1"
                echo [verify_launch] PC1 mod ready ^(%ELAPSED%s^)
            )
        )
    )
)

if not defined PC2_OK (
    net use Z: /delete /y >nul 2>&1
    net use Z: "%PC2_GAME_SHARE%" /user:%PC2_USER% %PC2_PASS% /persistent:no >nul 2>&1
    if not errorlevel 1 (
        if exist "Z:\ds2_seamless_coop.log" (
            findstr /C:"%BANNER%" "Z:\ds2_seamless_coop.log" >nul 2>&1
            if not errorlevel 1 (
                set "PC2_OK=1"
                echo [verify_launch] PC2 mod ready ^(%ELAPSED%s^)
            )
        )
        net use Z: /delete /y >nul 2>&1
    )
)

if defined PC1_OK if defined PC2_OK goto both_ready

if %ELAPSED% GEQ %TIMEOUT_S% goto timed_out
ping -n 4 127.0.0.1 >nul
set /a ELAPSED+=3
goto poll

:both_ready
echo [verify_launch] PASS - both mods initialized
exit /b 0

:timed_out
if not defined PC1_OK echo [verify_launch] FAIL - PC1 mod never reported ready
if not defined PC2_OK echo [verify_launch] FAIL - PC2 mod never reported ready
echo [verify_launch] Check the game actually launched, and that dinput8.dll is in the Game folder.
exit /b 1
