"""Runs <root>\\tools\\update.py, but "Unreal is open" only counts an editor or game of THIS folder (the backlog's test
copies run Unreal in their own folders at the same time). Usage: python upd.py <root> [update.py args]"""
import importlib.util
import os
import subprocess
import sys

root = os.path.abspath(sys.argv[1])
spec = importlib.util.spec_from_file_location("rim3d_update", os.path.join(root, "tools", "update.py"))
mod = importlib.util.module_from_spec(spec)
sys.modules["rim3d_update"] = mod
spec.loader.exec_module(mod)


def oursRunning():
    out = subprocess.run(["powershell", "-NoProfile", "-Command",
                          "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | ForEach-Object CommandLine"],
                         capture_output=True, text=True, creationflags=0x08000000).stdout
    mark = os.path.normcase(os.path.normpath(root)) + "\\game\\"
    return any(mark in os.path.normcase(l.replace("/", "\\")) for l in out.splitlines())


mod.game_running = oursRunning
sys.argv = [os.path.join(root, "tools", "update.py")] + sys.argv[2:]
sys.exit(mod.main())
