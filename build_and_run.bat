@echo off
setlocal
cd /d "%~dp0"
set "LOCUS_CONVERTER_BUILD=build\windows"
cmake -S . -B "%LOCUS_CONVERTER_BUILD%" -G "Visual Studio 17 2022" -A x64 -DLOCUS_CONVERTER_DESKTOP=ON
if errorlevel 1 exit /b 1
cmake --build "%LOCUS_CONVERTER_BUILD%" --config Release --parallel
if errorlevel 1 exit /b 1
"%LOCUS_CONVERTER_BUILD%\Release\locus-converter.exe"
exit /b %errorlevel%
