@echo off
type "%~dp0status.txt"
echo.
echo --- last log lines ---
powershell -NoProfile -Command "Get-Content \"%~dp0governor.log\" -Tail 15"
pause
