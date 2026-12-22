# Graves and death (branch claude/project-thread-nwsebb), 2026-12-22

Cloud work; no PR until the coordinator says the line is clear. Contains the idle-buildings branch
(claude/project-thread-2v93nl, commit 1f9bcbbc4, today's main in it): this branch is the combined result, merge this one. Design: `docs/design/burials.md`.

**What it does:** haulers bury our own dead, fill the graves in, and each grave says who, when and why. People who cared hold
a funeral and visit. Mass grave and pyre. X and F do it by hand. Enemies' bodies cost nothing: no jobs, moods or messages, and
they are gone after two days (sneed 2026-12-22); the player can still order one buried or burnt.

**Unreal side (never compiled, `uecheck.py` passes):** shovel loop for grave work, funeral guests face the grave, orders for a
selected body in the overseer box.

**To do on the PC:** compile; look at a funeral and at a body carried to a grave. **Art:** mass grave and pyre are plain
shapes and need models (one light job).
