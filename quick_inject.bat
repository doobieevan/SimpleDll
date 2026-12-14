@echo off
REM ============================================================
REM  StealthLiteInjector Quick Injection Script
REM  Usage: quick_inject.bat <pid> <path_to_dll>
REM  Example: quick_inject.bat 1234 C:\Games\MyGame\GameHook.dll
REM ============================================================

setlocal

if "%~2"=="" (
    echo Usage: %~nx0 ^<pid^> ^<path_to_dll^>
    echo.
    echo Example: %~nx0 1234 C:\Games\MyGame\GameHook.dll
    exit /b 1
)

set PID=%~1
set DLL_PATH=%~2

echo.
echo [StealthLiteInjector] Injecting into PID %PID%...
echo [StealthLiteInjector] DLL: %DLL_PATH%
echo.

if not exist "%DLL_PATH%" (
    echo [ERROR] DLL not found: %DLL_PATH%
    exit /b 1
)

echo [INFO] Starting injection...
StealthLiteInjector.exe %PID% "%DLL_PATH%"

if %errorlevel% equ 0 (
    echo.
    echo [SUCCESS] DLL injected successfully.
) else (
    echo.
    echo [ERROR] Injection failed (exit code %errorlevel%).
)

endlocal
