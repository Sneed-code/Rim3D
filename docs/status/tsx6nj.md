# Friendly newcomers (branch tsx6nj, on mks6fz-next)

Every day adds one to a number (up to 25); on days the colony is smaller, somebody may come and ask to join: any race, each with a story by Neon.
Less often: a strong one with an attack behind them, a harpy looking for a man (more harpies a week after she finds one), slavers with up to three cheap
people, a crashed pod. How it works: `docs/design/newcomers.md`.

- **Changed for it:** wanderers and crashed pods no longer come as random events, and the quest "a wanderer asks to join" is no longer drawn.
- **Save:** new section `newcomers`; old saves load.
- **Unreal:** button words and the race in the quest window, other words in the alerts. Not compiled in Unreal yet.
- **Smokes:** `quests` covers the window; it offers `WandererAsks` by name, which still works. No new smoke.
- **Not built:** voices (only the place for them), starting colonists of other races (sneed only asked).
