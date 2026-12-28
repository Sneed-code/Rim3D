# mks6fz-headroom: memory kept free while the PC compiles

- The PC's line (version 14) counts 5 GB for each compile job and leaves 6.5 GB out of the count, so more than 1 GB stays free
  even when `Save.cpp` (9 GB) and `Replay.cpp` (6 GB) are built side by side. Before, 3.5 GB a job filled the memory to 98%.
- Only `tools/prline/backlog.py`, its test and `docs/setup/pcqueue.md`; nothing in the game changed.
- To check on the next pack's compile: the lowest free memory in the line's log, and which executor `ubt.log` names.
- Smokes to add by hand: `none`
