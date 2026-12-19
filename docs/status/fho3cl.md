# fho3cl: Windows shadow errors caught before the PC (2026-12-18)

Why #649 (11 mechs) failed its PC test with C4458 (`Role` hid `AActor::Role`) although CI was green: its CI last ran
on 12-15, before `tools/uecheck.py` joined CI (12-17), and the queue trusted that old green. uecheck itself catches it.

- `tools/pcqueue/prtest.py`: uecheck runs again on the PR merged with main right before the compile (seconds); a
  finding fails the test with the lines in `errors`, no compile. Skipped (never blocking) if tree-sitter can't install.
- `tools/uecheck.py --add-ue-members <headers>`: adds engine classes; a plain second reader for class bodies tree-sitter
  gives up on. Added `UAnimInstance` (48 members) and two missing members. Main and all open PRs: no shadow hits.
  #634, #635, #638 have missing sim includes the new step will stop before a compile.
- Retry keeps its place: `pcqueue.py test ... --retry-of <failed job id>` queues the retry under the original time
  stamp (`<old id>-retry`, `-retry-2`...). Runner v19 kept only the first retry's place; v20 (sneed 12-18) keeps every
  retry's place. `pcqFind` prefers an exact id.
- Tests: tools/tests test_prtest (uecheck before compile), test_pcqueue (retry order).
