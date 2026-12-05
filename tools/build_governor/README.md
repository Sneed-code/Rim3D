# Build governor

A small background script (plain PowerShell, no AI) that keeps build and compile jobs out of your way.
It works for any project, not just Rim3D.

## What it does

Every 4 seconds it checks whether you are at the PC, what window is in front, whether a game or local AI
is running, total CPU, free RAM and GPU load. Then it sets the priority and CPU cores of build processes:

| Mode  | When | Build processes get |
|-------|------|---------------------|
| IDLE  | no keyboard/mouse for 5 min and nothing heavy running | Normal priority, all 16 cores |
| LIGHT | you are using the PC lightly | Below normal priority, all cores |
| BUSY  | a game is running, a browser/editor/game is in front, local AI (Pinokio, Ollama...) is working, other programs use over 30% CPU, free RAM is low, or the GPU is busy with something you have in front | Idle priority, and only as many cores as keep the whole PC near 80% CPU (minimum 2; squeezed to 2 when free RAM drops under 6 GB) |

It steps down to BUSY at once and steps back up only after ~20 calm seconds. Builds get the highest-numbered
cores, games and Windows mostly use the low ones.

Build processes are: UnrealBuildTool, cl, link, lib, clang, UnrealEditor-Cmd, ShaderCompileWorker, UnrealPak,
Blender, msbuild, cmake, ninja, ctest, make, gcc, cargo/rustc, tsc and similar, plus python/node/dotnet/cmd/
powershell when their command line looks like a build (update.py, smoke.ps1, package.ps1, RunUAT, `-run=`
commandlets, "build", "compile", webpack/vite), and every child of update.py, smoke.ps1, package.ps1 or RunUAT.
An interactive Unreal editor is treated as yours (it makes the PC BUSY), not as a build.

It only changes priority and CPU affinity of processes that are already running. It never kills, pauses,
restarts or starts anything, and does not touch lock files. New child processes (cl.exe and so on) inherit the
setting from their parent.

## Files (C:\Tools\BuildGovernor)

- `BuildGovernor.ps1`: the governor
- `install.ps1`: adds the hidden "BuildGovernor" logon task for your user (no admin) and starts it now
- `uninstall.ps1`: restores build processes, stops the governor and removes the task
- `off.cmd` / `on.cmd`: the off switch (creates or deletes a file called `off`; while off, it puts processes back as it found them)
- `status.cmd`: shows the current mode and the last log lines
- `status.txt`: current mode, rewritten every poll
- `governor.log`: one line per mode change, trimmed to the last few hundred lines
- `settings.json` (optional): override any setting at the top of the script, e.g. `{ "TargetTotalCpu": 70, "AwaySeconds": 600 }`

## Install

```powershell
powershell -ExecutionPolicy Bypass -File C:\Tools\BuildGovernor\install.ps1
```

Test without changing anything: `BuildGovernor.ps1 -DryRun -MaxLoops 3 -Dir <scratch folder>`.

## Cost

One `Get-Process` every 4 s, a full process scan at most every 15 s (sooner only when a new python/node/editor
process appears), and `nvidia-smi` at most every 12 s while builds are running. Well under 1% of one core.

The installed copy lives in `C:\Tools\BuildGovernor` (machine-wide, for any project). This folder is a copy for reference; to install from here, copy the folder to `C:\Tools\BuildGovernor` and run `install.ps1`.
