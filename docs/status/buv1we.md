# buv1we: game update reuses the PR line's art (2026-12-21)

Builds on PR 715 (Codex fingerprint fix). Each PR test copy starts from the newest merged copy's art, so after a
merge that copy holds the art of every merged PR; the batched game update then made all of it again in
`C:\Dev\Rim3D` (hair regrow, Codex chain, bodies). Now `update.py --art-from <copy>` takes each step's art from
that copy where the exact input hash matches its stamp there, and runs only the steps whose inputs differ.
The line passes it (backlog.py VERSION 9). Switch back: `"artFromLine": false` in the line's settings.json.

Not done: building Blender steps in the cloud ahead of time (their raw inputs and Blender setup live on the PC).
The per-step Blender cache from 12-16 stays as it was.
