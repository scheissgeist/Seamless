@echo off
REM Stage freshly-built DLL into dist/host and dist/joiner.
REM Called by build.bat at end of build.

setlocal
set "ROOT=%~dp0"
set "DLL=%ROOT%build\bin\Release\dinput8.dll"

if not exist "%DLL%" (
    echo [stage_dist] Built DLL not found at %DLL%
    exit /b 1
)

copy /Y "%DLL%" "%ROOT%dist\host\dinput8.dll"     >nul
copy /Y "%DLL%" "%ROOT%dist\joiner\dinput8.dll"   >nul
copy /Y "%DLL%" "%ROOT%Release\ds2_seamless_coop.dll" >nul 2>&1

echo [stage_dist] DLL staged to dist/host, dist/joiner, Release
exit /b 0
