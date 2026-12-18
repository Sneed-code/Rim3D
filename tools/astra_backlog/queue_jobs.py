# Queues the Astra backlog jobs as side-lane PC queue jobs (run where the queue folder is reachable):
#   python queue_jobs.py <queue folder>   (C:\Dev\Rim3D\game\Saved\PcQueue on the PC)
# Edit the list for new jobs; ids are local time + "aamamy" style tag + name.
import json, os, sys
q = sys.argv[1]
B = r"C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\_backlog"
jobs = [
 ("203600", "Mech_Disruptor_v2", ["Mech_Disruptor.glb", "manifest.json", "contact_sheet.jpg", "REPORT.md"]),
 ("203601", "NeonRemake_GunsCore", ["Gun_Minigun/Gun_Minigun.glb", "Gun_LMG/Gun_LMG.glb", "ShipComputerCore/ShipComputerCore.glb", "contact_sheet.jpg", "REPORT.md"]),
 ("203602", "AncientRuinWalls", ["AncientWall_Kit.glb", "manifest.json", "contact_sheet.jpg", "REPORT.md"]),
 ("203603", "FencesBridges", ["Fence_Kit_Wood.glb", "Fence_Kit_Steel.glb", "Fence_Kit_Stone.glb", "Bridge_Kit.glb", "HeavyBridge_Kit.glb", "contact_sheet.jpg", "REPORT.md"]),
]
for t, name, want in jobs:
    jid = f"20261215-{t}-aamamy-astra-{name.lower()}"
    job = {"id": jid, "name": f"aamamy-astra-{name}", "cmd": ["python", B + r"\run_astra.py", name, "--want"] + want,
           "cwd": B, "added": "2026-12-15 20:36:00", "timeoutMin": 360, "lane": "side", "tag": "aamamy",
           "parallel": True, "thread": "Keep Astra busy (aamamy): Astra backlog"}
    tmp = os.path.join(q, "pending", jid + ".tmp")
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(job, f, indent=1)
    os.replace(tmp, os.path.join(q, "pending", jid + ".json"))
    print(jid)
