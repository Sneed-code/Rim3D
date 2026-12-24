The main character's full-screen profile (sneed, 2026-12-22; `docs/design/character-profile.md`, `talents.md`): the new
**Character** tab right of Blueprint, P or I opens it and **pauses the game**; pages Gear (worn, live picture, weapons, a bag
six wide, what lies within reach), Health, Skills and Talents. The main character starts at **0 in every skill** and has a
**level** (talent points + 1). **Four talent trees**: cybernetics, biology, psy, engineering, 21 talents, all about fighting;
the old building, carrying and trading talents are gone. Four talents wait for the story (`story`, `setStoryGate`). New talent
effects: damage taken, melee, bullet and blast damage, recoil, wait between shots, healing. Smoke `profile`. Checked in the
cloud (sim tests, the page's real code drawn with ImGui); **not yet compiled or played in Unreal**.

**Goes in after PR #640** (its "skills start at 0" line is copied here word for word): alone, the `house` scenario fails on one or
two hauling jobs, because the main character builds slower at skill 0; merged with #640 (faster work by skill) both seeds
pass (checked 2026-12-22). The main story branch (g4wdww) contains this one, so this goes in before it.
