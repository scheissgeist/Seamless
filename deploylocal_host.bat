@echo off
REM Deploy the host payload to THIS machine's DS2 Game folder.
REM Reads PC1_GAME_DIR from local.env.bat.
REM
REM Pushes dinput8.dll, ds2_seamless_coop.ini, ds2_server_public.key
REM into DS2's install folder. Does NOT touch the Server/ subdirectory
REM since that runs out of dist/host/Server (StartServer.bat launches
REM it from there).

setlocal
set "ROOT=%~dp0"
set "LOCAL_ENV=%ROOT%local.env.bat"

if not exist "%LOCAL_ENV%" (
    echo [deploylocal_host] Missing local.env.bat
    exit /b 1
)
call "%LOCAL_ENV%"

if not defined PC1_GAME_DIR (
    echo [deploylocal_host] PC1_GAME_DIR not set in local.env.bat
    exit /b 1
)

if not exist "%PC1_GAME_DIR%\DarkSoulsII.exe" (
    echo [deploylocal_host] DarkSoulsII.exe not found at %PC1_GAME_DIR%
    exit /b 1
)

set "SRC=%ROOT%dist\host"

for %%F in (dinput8.dll ds2_seamless_coop.ini ds2_server_public.key) do (
    if not exist "%SRC%\%%F" (
        echo [deploylocal_host] Missing source file: %SRC%\%%F
        exit /b 1
    )
)

copy /Y "%SRC%\dinput8.dll"           "%PC1_GAME_DIR%\dinput8.dll"           >nul
set "R1=%ERRORLEVEL%"
copy /Y "%SRC%\ds2_seamless_coop.ini" "%PC1_GAME_DIR%\ds2_seamless_coop.ini" >nul
set "R2=%ERRORLEVEL%"
copy /Y "%SRC%\ds2_server_public.key" "%PC1_GAME_DIR%\ds2_server_public.key" >nul
set "R3=%ERRORLEVEL%"

if "%R1%%R2%%R3%"=="000" (
    echo [deploylocal_host] PC1 host deploy OK
    exit /b 0
) else (
    echo [deploylocal_host] PC1 host deploy FAILED dll=%R1% ini=%R2% key=%R3%
    echo Is DS2 running locally?
    exit /b 1
)
