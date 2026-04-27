@echo off
REM Build the Seamless Co-op DLL via cmake. Outputs to build/Release/.
REM The DLL is then staged into dist/host/ and dist/joiner/ by
REM stage_dist.bat (called automatically at end).

setlocal
set "ROOT=%~dp0"

if not exist "%ROOT%build" (
    echo [build] build/ does not exist. Configuring with cmake...
    pushd "%ROOT%"
    cmake -B build -A x64
    if errorlevel 1 (
        echo [build] cmake configure FAILED
        popd
        exit /b 1
    )
    popd
)

pushd "%ROOT%"
cmake --build build --config Release
set "BUILD_RC=%ERRORLEVEL%"
popd

if not "%BUILD_RC%"=="0" (
    echo [build] cmake build FAILED rc=%BUILD_RC%
    exit /b %BUILD_RC%
)

call "%ROOT%stage_dist.bat"
exit /b %ERRORLEVEL%
