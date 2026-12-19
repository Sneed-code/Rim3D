# PR test line (j1o1mc)

2026-12-18: PR tests run one at a time in their own copies, from `C:\Dev\Rim3D-backlog\backlog.py` on the PC. Any thread adds
a PR with `backlog.py add <PR number> [smokes]`; `pcqueue.py test` passes on to it (`docs/setup/pcqueue.md` "PR tests").
Merged: #688 (= #631 with the live fire kept inside its cell budget). Next: the backlog from #634 on, oldest first.
The line's code is in `tools/prline/` (installs itself on the PC when `VERSION` goes up). Hook for number tweaks: exit 0 from
`tools/fastlane.py --pr N` skips the copy and the test, anything else is tested as usual.
2026-12-19: game updates are batched (one when the line is empty); toggle `updateAfterEachMerge` in the line's `settings.json`.
