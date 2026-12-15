# Status notes

Every PR writes its status in its own file, `docs/status/<branch-suffix>.md`, where the suffix is the last part of
the branch name (`claude/project-thread-8t18f7` -> `8t18f7.md`). Never edit `STATUS.md` or another thread's note:
one file per branch means parallel PRs never conflict.

**Writing a note.** First line: `# <short title> (<date>)`. Then the same kind of paragraph the old log had: what
changed, who asked (sneed and date), which parts (sim, Unreal, data, art steps), which design doc has the detail, and
anything a later task must know (bold it). A follow-up PR on the same branch edits that branch's note.

**Reading the newest notes** at the start of a task:

```
git log --diff-filter=A --name-only --format=%as -- docs/status | head -40
```

lists notes newest first. `archive-2026-12-14.md` holds everything before this folder existed, including stage
progress, "Next", "Waiting on sneed" and the bold rules older plans point to.
