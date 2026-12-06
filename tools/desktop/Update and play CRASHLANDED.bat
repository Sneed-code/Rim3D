@echo off
rem Desktop shortcut: always plays the newest CRASHLANDED (docs/setup/update.md "Desktop shortcut").
rem Lives outside the game folder (on the desktop), so it works whatever branch C:\Dev\Rim3D was left on:
rem waits for any update that is running, puts the folder back on main (local changes go to git stash, never lost),
rem then runs tools\update-and-play.bat (pull, build, art steps, start the game).
title Update and play CRASHLANDED
cd /d C:\Dev\Rim3D || (echo The game folder C:\Dev\Rim3D was not found. & pause & exit /b 1)

:waitlock
if exist game\Saved\ArtSteps\update.lock (
  for /f "usebackq tokens=1" %%p in ("game\Saved\ArtSteps\update.lock") do (
    tasklist /FI "PID eq %%p" /NH 2>nul | find /i "python" >nul && (
      echo Another update is still running ^(making the newest version^). Waiting for it to finish...
      timeout /t 15 /nobreak >nul
      goto waitlock
    )
  )
  rem No python update owns the lock (it died, or its number was reused): remove it.
  echo Removing a stale update lock ^(no update is running^).
  del /f /q game\Saved\ArtSteps\update.lock
)

set "BR="
for /f "delims=" %%b in ('git rev-parse --abbrev-ref HEAD') do set "BR=%%b"
if /i not "%BR%"=="main" (
  echo The game folder was on "%BR%", not main. Switching back to main ^(local changes are kept in git stash^).
  git checkout -- game/Config/DefaultEngine.ini 2>nul
  git stash push -m "desktop shortcut: changes left on %BR%"
  git checkout main
  if errorlevel 1 (
    echo.
    echo Could not switch the game folder to main ^(see above^). Tell Claude: "the game folder is stuck off main".
    pause
    exit /b 1
  )
)

call tools\update-and-play.bat
