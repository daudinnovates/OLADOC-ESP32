@echo off
:: Force the script to run in the current folder
cd /d "%~dp0"

set "COMPILER=C:\Users\hp\C++ Compiler\mingw64\bin\g++.exe"
set "OUTPUT=oladoc.exe"

echo Compiling C++ files...
"%COMPILER%" -std=c++17 -Wall -Wextra *.cpp -o "%OUTPUT%"

:: Use a more reliable error check
if %ERRORLEVEL% NEQ 0 (
    echo.
    echo [ERROR] Build failed. Please read the compiler errors above.
    pause
    exit /b 1
)

echo.
echo [SUCCESS] Build succeeded: %OUTPUT%
echo Starting program...
echo --------------------------------------------------
"%OUTPUT%"
pause
