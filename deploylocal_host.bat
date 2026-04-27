@echo off
REM Deploy the host payload to THIS machine's DS2 Game folder.
REM Reads PC1_GAME_DIR from local.env.bat.
REM
REM Pushes dinput8.dll, ds2_seamless_coop.ini, ds2_server_public.key
REM into DS2's install folder. Does NOT touch the Server/ subdirectory
REM since that runs out of dist/host/Server (StartServer.bat launches
REM it from there).

REM No setlocal: when called from devloop.bat, env is already loaded.
REM Re-loading local.env.bat under nested setlocal hits a cmd parser bug
REM with the \\ in PC2_GAME_SHARE expansion path.
set "ROOT=%~dp0"

if not defined PC1_GAME_DIR call "%ROOT%local.env.bat"

if not defined PC1_GAME_DIR goto missing_pc1
goto pc1_var_ok
:missing_pc1
echo [deploylocal_host] PC1_GAME_DIR not set in local.env.bat
exit /b 1
:pc1_var_ok

REM Avoid parenthesized blocks while PC1_GAME_DIR contains (x86) — cmd's
REM nested-paren parser treats that closing paren as block end. Use goto.
if exist "%PC1_GAME_DIR%\DarkSoulsII.exe" goto pc1_ok
echo [deploylocal_host] DarkSoulsII.exe not found at %PC1_GAME_DIR%
exit /b 1
:pc1_ok

set "SRC=%ROOT%dist\host"

if not exist "%SRC%\dinput8.dll"            goto missing_src
if not exist "%SRC%\ds2_seamless_coop.ini"  goto missing_src
if not exist "%SRC%\ds2_server_public.key"  goto missing_src
goto src_ok
:missing_src
echo [deploylocal_host] Missing source file under %SRC%
exit /b 1
:src_ok

copy /Y "%SRC%\dinput8.dll"           "%PC1_GAME_DIR%\dinput8.dll"           >nul
set "R1=%ERRORLEVEL%"
copy /Y "%SRC%\ds2_seamless_coop.ini" "%PC1_GAME_DIR%\ds2_seamless_coop.ini" >nul
set "R2=%ERRORLEVEL%"
copy /Y "%SRC%\ds2_server_public.key" "%PC1_GAME_DIR%\ds2_server_public.key" >nul
set "R3=%ERRORLEVEL%"

if "%R1%%R2%%R3%"=="000" goto deploy_ok
echo [deploylocal_host] PC1 host deploy FAILED dll=%R1% ini=%R2% key=%R3%
echo Is DS2 running locally?
exit /b 1
:deploy_ok
echo [deploylocal_host] PC1 host deploy OK
exit /b 0
