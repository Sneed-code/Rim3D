# The player's party (2027-01-01)

sneed (2027-01-01): pawns join your party and act by themselves for your goals, with common sense, no orders; any number; drag-select
or tap and P; groups; at home their own work or, with a toggle, at your side; they copy what you do; leave, ungroup, send home; fast
travel takes them. Rules, keys, how other systems ask for it: `docs/design/party.md`. On top of `mks6fz-next` bbaf45282 and
`3nrc2z` ea124f1c0 (named fast travel points, joined in here).

**Sim:** `PlayerParty` (who, where, fights, seats, carrying), `FollowJobs.cpp` (copying the work), `SimParty.cpp` (from map to map, commands, the one list
`Sim::party()`), `PartyCommand`, save section `party` 1, `Rules/PartyRules.json`. **Unreal:** `PartyPanelSubsystem` (key, window, line while walking),
a Join / Leave button beside Draft, a P on the faces, the trip window starts with the party picked.

**Keys:** P is the party now. The character's page moved from P to **Enter** (I opens it too); a saved P for it moves by itself.

**Decided here:** the two empty doors of 3nrc2z for the party (`travelCompanions`, `companionsTravelled`, with `bringCompanions`) are gone: the party follows by
one rule however the player gets to another map, `sharePartyLead`. Its `freeSpotsRound` is used for where they stand.

**Never compiled or run in Unreal.** Smokes: new `party` (what people do there is only written down, `PARTY CHECK`), then hud, orders, devtravel, joinedwalk,
profile, saves, load. Look at: the window at 1080p and 4K; forty people round you on a stair or in a small room; running bodies when they catch up;
the P on small faces; Enter after typing a name must not open the character page.

**Clashes to expect:** `JobSystem.cpp` (step kinds, `pickCandidate`), `Fighters.cpp` draft, `Sim.cpp` step order (party after the commands and before field care),
the end of `SaveData` and of the command list, `KeyBindings`, `PanelsPawnInspect.cpp` beside Draft. New duties for people must ask `partyWith(reg, pawn)`.

**Tests (Linux, whole build from new, 2027-01-01):** all 50 simulated games and 4218 of 4219 unit
tests pass. The one: `LooseJointTests` "a heap of limbs stays cheap" took 61 ms where 60 is the limit on this 2.8 GHz cloud machine, each time;
neither its code nor its data is touched here. 200 members cost about 2 ms a step. Windows: see the online run.

Smokes to add by hand: `panels protagonist`
