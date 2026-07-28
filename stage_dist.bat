@echo off
REM Stage freshly-built DLL into dist/host, dist/joiner and Release.
REM Called by build.bat at end of build.
REM
REM Every copy is checked. This used to suppress all three results and print an
REM unconditional success line, so a locked or missing destination left a STALE
REM DLL in dist/ while build.bat still reported success -- and that stale binary
REM then got deployed to both PCs. Silent staleness is the exact failure this
REM script exists to prevent.

setlocal enabledelayedexpansion
set "ROOT=%~dp0"
set "DLL=%ROOT%build\bin\Release\dinput8.dll"

if not exist "%DLL%" (
    echo [stage_dist] Built DLL not found at %DLL%
    exit /b 1
)

set "FAILED="

call :stage "%ROOT%dist\host\dinput8.dll"          host
call :stage "%ROOT%dist\joiner\dinput8.dll"        joiner
call :stage "%ROOT%Release\ds2_seamless_coop.dll"  Release

if defined FAILED (
    echo [stage_dist] FAILED to stage:!FAILED!
    echo [stage_dist] Is DS2 running, or a destination folder missing?
    exit /b 1
)

for %%F in ("%DLL%") do echo [stage_dist] staged %%~tF  %%~zF bytes  to dist/host, dist/joiner, Release
exit /b 0

:stage
copy /Y "%DLL%" %1 >nul 2>&1
if errorlevel 1 set "FAILED=%FAILED% %2"
goto :eof
