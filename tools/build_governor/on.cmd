@echo off
del "%~dp0off" 2>nul
schtasks /run /tn "BuildGovernor" >nul 2>&1
echo Build governor switched ON.
