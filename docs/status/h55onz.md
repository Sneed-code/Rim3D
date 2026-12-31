# Recipes and tech tree page (h55onz)

Only a tool, nothing in the game changes. `tools/recipe_page/` makes a private page for sneed from the data files:
materials, recipes, research, the tech tree and a list of what looks wrong. How to make it again: its README.
Read from frontier c372f7a7 against main ed7d09d7 on 12-29. No PR yet (can ride along with any pack).

## 12-31: everything on "what looks wrong" fixed

On mks6fz-last. For the small pack after the last one; no PR of its own. Never compiled in Unreal.
Rules and choices: `docs/design/sources.md` "Honest recipes", `docs/design/items-used.md`; the check: `tools/check_recipes.py`.
Joining: a branch that adds recipes, benches or research must pass `python3 tools/check_defs.py`; its messages say what to
add. Unreal side touched: `ColonyHudTabs.cpp` (research tab), `OrdersZonePanel.cpp`, `ColonyHudScreens.cpp`. No art, no PC files.
Checked on Linux: all 4,110 unit tests and the simulated games, check_defs, uecheck, simcheck of the three files. No Windows build.
