# Build governor

A small background script (plain PowerShell, no AI) that keeps build and compile jobs out of your way.
It works for any project, not just Rim3D.

## What it does

It is purely resource based: it does not care whether you are at the PC or which window is in front.
Every 2 seconds it measures how much CPU everything that is *not* a build uses, free RAM, GPU load and
VRAM (every ~10 s, only while builds run), and whether a program is starting up. Then it gives build
processes whatever is left over:

- **Cores:** as many as keep the whole PC near **85% CPU**. With other programs using 10%, builds get
  about 12 of the 16 threads; with a game using 50%, about 5.
- **Starting programs:** when a new program climbs past ~1 core of CPU or 500 MB of RAM within 45 s of
  starting (a game or heavy app loading), an extra 25% of CPU is kept free until 15 s after its last
  spike, so it loads at full speed. Browsers, terminals, Claude and similar are ignored for this.
- **RAM:** below 8 GB free, build cores shrink in step; at 4 GB free or less they drop to 1 core.
- **GPU:** above 70% GPU load an extra 10% CPU is kept free (games are often CPU-bound on their render
  thread). Under 1.5 GB free VRAM, builds are capped at half the cores.
- **Priority:** always **Below normal**, or **Idle** while other programs use 15%+ CPU, something is
  starting, or RAM/VRAM is tight, so whatever you are using always wins the scheduler.

Load going up cuts build cores at the next poll (about 2 s). Load going down gives cores back gradually,
two per poll once the spike has faded. Builds get the highest-numbered cores; games and Windows mostly
use the low ones.

Build processes are: UnrealBuildTool, cl, link, lib, clang, UnrealEditor-Cmd, ShaderCompileWorker, UnrealPak,
Blender, msbuild, cmake, ninja, ctest, make, gcc, cargo/rustc, tsc and similar, plus python/node/dotnet/cmd/
powershell when their command line looks like a build (update.py, smoke.ps1, package.ps1, RunUAT, `-run=`
commandlets, "build", "compile", webpack/vite), and every child of update.py, smoke.ps1, package.ps1 or RunUAT.
An interactive Unreal editor is treated as yours and its CPU counts as other load, not as a build.

It only changes priority and CPU affinity of processes that are already running. It never kills, pauses,
restarts or starts anything, and does not touch lock files. New child processes (cl.exe and so on) inherit the
setting from their parent.

## Files (C:\Tools\BuildGovernor)

- `BuildGovernor.ps1`: the governor
- `install.ps1`: adds the hidden "BuildGovernor" logon task for your user (no admin) and starts it now
- `uninstall.ps1`: restores build processes, stops the governor and removes the task
- `off.cmd` / `on.cmd`: the off switch (creates or deletes a file called `off`; while off, it puts processes back as it found them)
- `status.cmd`: shows the current setting and the last log lines
- `status.txt`: current priority, cores, CPU/RAM/GPU/VRAM, rewritten every poll
- `governor.log`: one line per real change (priority, or 2+ cores), trimmed to the last few hundred lines
- `settings.json` (optional): override any setting at the top of the script, e.g. `{ "TargetTotalCpu": 75, "ReserveRamMB": 6144 }`

## Install

```powershell
powershell -ExecutionPolicy Bypass -File C:\Tools\BuildGovernor\install.ps1
```

Test without changing anything: `BuildGovernor.ps1 -DryRun -MaxLoops 3 -Dir <scratch folder>`.

## Cost

One `Get-Process` every 2 s, a full process scan at most every 15 s (sooner only when a new python/node/editor
process appears), and `nvidia-smi` at most every 10 s while builds are running. About 1% of one core.
