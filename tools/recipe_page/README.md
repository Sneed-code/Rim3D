# The recipes and tech tree page

A private page for sneed: every material and its sources, everything that can be made or built, every research project,
the tech tree, and what looks wrong in the data. Everything comes from the game's own data files.

Make it again (about a minute, needs g++ and Pillow):

```
git fetch origin main <newest pack branch>
python3 tools/recipe_page/make.py --pack origin/<newest pack branch> --game origin/main --out /tmp/out
```

`--pack` is the newest pack with all waiting content, `--game` is what sneed plays now; the difference is marked
"not in your game yet". Then publish the five files of `/tmp/out` as a new version of the same page (its link is in
project memory, recipe-page-h55onz.md).

- `dump_defs.cpp` loads a data folder with the game's own loader, because the loader adds plastic to modern costs.
- `make.py` sorts it, lays out the tree and looks for faults ("findings"). The page never changes the game.
- `page.html` is the page. Times: craft, build and research speed come from the rules and `tuning.json`.
