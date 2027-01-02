# Pack "town" (12-27): the first half of "more", on mks6fz-sky

Branch `claude/project-thread-mks6fz-town`. The pack `more` was 2,577 files and is tested in two halves (sneed, 12-27: no gigantic packs). This half is town life; `more` comes
right after it with the fights, the winged and scaled races, spells, cloth, eggs, voices and gore. Compiled and tried on the PC 12-30/31. Taken from the history of `more` up to
b359403b5 plus the last commits of its branches, and every fix `more` got later that touches them.

**Holds** (each has its own note here): j1te75 (slaves overseeing), xsjp30 (job titles), 31sfau (smooth ground), dwphya (jungle), rm19xx 63ff8fb3a (the ship's AI and its quest),
dprq3q 1ba0f59f0 (economy, goods wagons, freight trains), iytdq6 c7efb8387 (beliefs, the Party Line, the Guess, towns of 60), 3rk0iu (boats, fishing), bc2w0h (motions), 8739yj (feasts),
rppb7h 8a494c980 (massage, the role), h4cfdf (wildlife), puuo1a be2a61245 (pools, swimming), 8bzruw 39836b427 (loose things), bap06y b4ca317d4 (telekinesis, ability bar),
pqcpx5 (smokes), au80ad 851e65f57 (the few children of Thalassa, with every age check and its tests).

**On the PC before its test:** `python tools/pack_files.py --ref origin/<branch>` names what is missing. Everything was there on 12-24, except what replaces a file older packs use:
`_cloud/dwphya/PlantLibrary_new` over `PlantLibrary`, and the 22 town pieces of `iytdq6/town-kit.tar.gz` (NOT 5vezlm's newer kit, that belongs to `more`).

**Art steps:** new `mind-art`, `convoy-packs`, `child-art`; changed `garments-fit`, `animal-art`; those that follow from new files.

**Smokes that come by themselves:** pool boats feasts scenes insectlair mind profile convoys devtravel and those of the changed files.

- **Smokes to add by hand:** `quests hud`

Look at: a hillside with "Smooth ground" Off, Low and High; the forest's edge from 2 m and 10 m; a goods wagon with its animals.

Sim halves of convoys, boats, feasts, insectlair, mind, pool, scenes ran in the cloud for `more` on 12-25 (`mks6fz-more.md`).

**Trial on the PC, 12-30/31:** all due art steps, then 15 smokes, all passed on a6063fb6b (`docs/gate/logs/town-tests.txt`). Known: the overseer sees the insect lair nearly black (exposure
stands at 8.84 EV); mended in the next pack.
