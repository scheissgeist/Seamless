@echo off
setlocal EnableExtensions EnableDelayedExpansion

set "ROOT=%~dp0"
set "SERVER_PUBLIC=%ROOT%Server\Saved\default\public.key"
set "SERVER_PRIVATE=%ROOT%Server\Saved\default\private.key"
set "VERIFY_FAILED=0"

echo ================================================
echo   DS2 Seamless Co-op - Key Verification
echo ================================================
echo.

if not exist "%SERVER_PUBLIC%" (
    echo [VERIFY] ERROR: Server public key missing:
    echo [VERIFY]   %SERVER_PUBLIC%
    exit /b 1
)

if not exist "%SERVER_PRIVATE%" (
    echo [VERIFY] ERROR: Server private key missing:
    echo [VERIFY]   %SERVER_PRIVATE%
    exit /b 1
)

call :HashFile "%SERVER_PUBLIC%" SERVER_HASH
if errorlevel 1 exit /b 1

echo [VERIFY] Source of truth:
echo [VERIFY]   %SERVER_PUBLIC%
echo [VERIFY]   MD5 !SERVER_HASH!
echo.

call :CheckRequired "%ROOT%ds2_server_public.key" "Host package ds2_server_public.key"
call :CheckOptional "%ROOT%..\joiner\ds2_server_public.key" "Sibling joiner ds2_server_public.key"
call :CheckOptional "%ROOT%..\..\Release\ds2_server_public.key" "Repo Release ds2_server_public.key"

call :DetectGameDir
if defined GAME_DIR (
    if exist "!GAME_DIR!\ds2_server_public.key" (
        call :CheckOptional "!GAME_DIR!\ds2_server_public.key" "Installed game ds2_server_public.key"
    ) else (
        echo [VERIFY] WARN: Detected DS2 install but no key file found there:
        echo [VERIFY]   !GAME_DIR!\ds2_server_public.key
    )
)

echo.
if "%VERIFY_FAILED%"=="0" (
    echo [VERIFY] All checked key files match.
    exit /b 0
)

echo [VERIFY] Key verification FAILED. Refusing to start Server.exe.
exit /b 1

:CheckRequired
set "CHECK_PATH=%~f1"
set "CHECK_LABEL=%~2"
if not exist "%CHECK_PATH%" (
    echo [VERIFY] ERROR: %CHECK_LABEL% missing:
    echo [VERIFY]   %CHECK_PATH%
    set "VERIFY_FAILED=1"
    goto :eof
)
call :CompareHash "%CHECK_PATH%" "%CHECK_LABEL%"
goto :eof

:CheckOptional
set "CHECK_PATH=%~f1"
set "CHECK_LABEL=%~2"
if not exist "%CHECK_PATH%" goto :eof
call :CompareHash "%CHECK_PATH%" "%CHECK_LABEL%"
goto :eof

:CompareHash
set "CHECK_PATH=%~f1"
set "CHECK_LABEL=%~2"
call :HashFile "%CHECK_PATH%" CHECK_HASH
if errorlevel 1 (
    set "VERIFY_FAILED=1"
    goto :eof
)

if /I "!CHECK_HASH!"=="!SERVER_HASH!" (
    echo [VERIFY] OK: %CHECK_LABEL%
    echo [VERIFY]   %CHECK_PATH%
    echo [VERIFY]   MD5 !CHECK_HASH!
) else (
    echo [VERIFY] ERROR: %CHECK_LABEL% does not match server key
    echo [VERIFY]   %CHECK_PATH%
    echo [VERIFY]   expected !SERVER_HASH!
    echo [VERIFY]   actual   !CHECK_HASH!
    set "VERIFY_FAILED=1"
)
echo.
goto :eof

:HashFile
set "%~2="
set "RAW_HASH="
for /f "skip=1 delims=" %%H in ('certutil -hashfile "%~f1" MD5 ^| findstr /R "^[0-9A-Fa-f][0-9A-Fa-f ]*$"') do (
    set "RAW_HASH=%%H"
    goto :HashFound
)
echo [VERIFY] ERROR: Could not hash file:
echo [VERIFY]   %~f1
exit /b 1

:HashFound
set "RAW_HASH=!RAW_HASH: =!"
set "%~2=!RAW_HASH!"
exit /b 0

:DetectGameDir
set "GAME_DIR="
set "DS2=steamapps\common\Dark Souls II Scholar of the First Sin\Game"

if exist "C:\Program Files ^(x86^)\Steam\%DS2%\DarkSoulsII.exe" set "GAME_DIR=C:\Program Files (x86)\Steam\%DS2%"
if not defined GAME_DIR if exist "C:\Program Files\Steam\%DS2%\DarkSoulsII.exe" set "GAME_DIR=C:\Program Files\Steam\%DS2%"
if not defined GAME_DIR if exist "D:\Steam\%DS2%\DarkSoulsII.exe" set "GAME_DIR=D:\Steam\%DS2%"
if not defined GAME_DIR if exist "D:\SteamLibrary\%DS2%\DarkSoulsII.exe" set "GAME_DIR=D:\SteamLibrary\%DS2%"
if not defined GAME_DIR if exist "E:\Steam\%DS2%\DarkSoulsII.exe" set "GAME_DIR=E:\Steam\%DS2%"
if not defined GAME_DIR if exist "E:\SteamLibrary\%DS2%\DarkSoulsII.exe" set "GAME_DIR=E:\SteamLibrary\%DS2%"
if not defined GAME_DIR if exist "F:\Steam\%DS2%\DarkSoulsII.exe" set "GAME_DIR=F:\Steam\%DS2%"
if not defined GAME_DIR if exist "F:\SteamLibrary\%DS2%\DarkSoulsII.exe" set "GAME_DIR=F:\SteamLibrary\%DS2%"
if not defined GAME_DIR if exist "G:\Steam\%DS2%\DarkSoulsII.exe" set "GAME_DIR=G:\Steam\%DS2%"
if not defined GAME_DIR if exist "G:\SteamLibrary\%DS2%\DarkSoulsII.exe" set "GAME_DIR=G:\SteamLibrary\%DS2%"
goto :eof
