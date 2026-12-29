@echo off
rem The game on its title screen: Continue, New colony, Load, Settings and Quit.
rem Testing things in the game: F10, Developer options (docs/design/dev-events.md). Runs this copy as it is; tools\update-and-play.bat updates it first.
rem Extra arguments are passed on, e.g. play.bat -ResX=2560 -ResY=1440.
set "REPO=%~dp0.."
set "EDITOR=C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
start "" "%EDITOR%" "%REPO%\game\Rim3D.uproject" /Game/Levels/DefaultLevel -game -windowed -ResX=1920 -ResY=1080 -nosplash %*
