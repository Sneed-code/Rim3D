# The gate before a pack's PR

    git fetch origin
    python3 tools/pack_gate.py --base <the pack before it, or origin/main> --ref origin/<branch>

Exit code 0 means the pack may get its PR; every `FAIL` line keeps it out. It only reads, and takes one to three minutes.

- The rules, each with its lesson and with what holds it: `python3 tools/gate_rules.py --list`. The table is checked too: a rule whose check
  was removed or renamed is a `FAIL`.
- **What a script can decide** is decided by a script, here or in the checks GitHub runs.
- **What it can't decide** needs a written answer with proof. The gate prints the lines or files in question and a digest of them. The answer
  goes in `docs/gate/<name>.json` (`<name>` = the branch name after `project-thread-`):

      {"clock": {"digest": "1a2b3c4d5e",
                 "answer": "All three only write the time to the log; the check counts sim steps.",
                 "proof": "commit:0a1b2c3d4"}}

  `proof` is a commit of this pack, or a log committed with it (`log:docs/gate/logs/compile.txt`). A log names the commit it was made on
  (`commit <sha>`). `compiled`, `files-there`, `scene` and `art-run` take only a log. When the lines change, the digest changes and the old
  answer no longer counts.
- The pack's note `docs/status/<name>.md` has the line ``Smokes to add by hand: `a b c` `` (or `none`).
- Never loosen a rule so that a pack passes. A new cause of a failed test gets a line in the table the same day.

The gate doesn't start by itself: whoever makes the PR runs it.
