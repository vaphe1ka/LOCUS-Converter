@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem Execute a temporary copy so a fast-forward may replace this launcher.
if /I "%LOCUS_CONVERTER_BAT_WORKER%"=="1" goto :worker
set "LOCUS_CONVERTER_BAT_WORKER=1"
set "LOCUS_CONVERTER_ROOT=%~dp0"
set "LOCUS_CONVERTER_TEMP=%TEMP%\locus-converter-%RANDOM%-%RANDOM%.bat"
copy /y "%~f0" "%LOCUS_CONVERTER_TEMP%" >nul
if errorlevel 1 exit /b 1
call "%LOCUS_CONVERTER_TEMP%" %*
set "LOCUS_CONVERTER_EXIT=%ERRORLEVEL%"
del /q "%LOCUS_CONVERTER_TEMP%" >nul 2>&1
exit /b %LOCUS_CONVERTER_EXIT%

:worker
cd /d "%LOCUS_CONVERTER_ROOT%"
if errorlevel 1 exit /b 1
if /I "%LOCUS_SKIP_PULL%"=="1" goto :build
where git >nul 2>&1
if errorlevel 1 (
    echo [LOCUS-Converter] Git is required for updates.
    exit /b 1
)
git status --porcelain > "%LOCUS_CONVERTER_TEMP%.status"
if errorlevel 1 goto :git_failed
for %%F in ("%LOCUS_CONVERTER_TEMP%.status") do if not "%%~zF"=="0" goto :dirty
del /q "%LOCUS_CONVERTER_TEMP%.status" >nul 2>&1
echo [LOCUS-Converter] Pulling latest changes - fast-forward only...
git pull --ff-only
if errorlevel 1 goto :git_failed
goto :build

:dirty
echo [LOCUS-Converter] Local changes detected. Commit them or explicitly use LOCUS_SKIP_PULL=1.
del /q "%LOCUS_CONVERTER_TEMP%.status" >nul 2>&1
exit /b 1

:git_failed
del /q "%LOCUS_CONVERTER_TEMP%.status" >nul 2>&1
echo [LOCUS-Converter] Git update failed; build canceled.
exit /b 1

:build
set "LOCUS_CONVERTER_BUILD=build\windows"
cmake -S . -B "%LOCUS_CONVERTER_BUILD%" -G "Visual Studio 17 2022" -A x64 -DLOCUS_CONVERTER_DESKTOP=ON
if errorlevel 1 exit /b 1
cmake --build "%LOCUS_CONVERTER_BUILD%" --config Release --parallel
if errorlevel 1 exit /b 1
"%LOCUS_CONVERTER_BUILD%\Release\locus-converter.exe"
exit /b %errorlevel%
