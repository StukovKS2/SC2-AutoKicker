@echo off
setlocal
cd /d "%~dp0"
cmake -S . -B build -A x64 || goto failed
cmake --build build --config Release --parallel || goto failed
echo.
echo Built: build\Release\SC2AutoKicker.exe
pause
exit /b 0
:failed
echo.
echo Build failed. If the overlay is loaded in SC2, press End in SC2 first.
pause
exit /b 1
