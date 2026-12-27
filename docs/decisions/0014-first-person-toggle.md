# 0014: First person comes back as a switch, with its own gun holds

2026-12-27, sneed. Replaces the "third person only" part of 0012; third person stays the way the game starts.

- **Caps Lock switches between third and first person**, with any weapon in hand (sneed: "capslock = toggle for first
  person mode (regardless of weapon)"). The choice is kept between sessions.
- First person went wrong before because it "used the same" holds as third person. So every gun has **a hold of its own for
  the eye**, `data/defs/FirstPerson`: hip, aim, reload, recoil ([first-person.md](../design/first-person.md)). Third person
  holds are untouched, and changing one never changes the other.
- The player keeps their own body in first person: arms, clothes, legs and shadow. Only the head is not drawn. The old
  separate arms (`UGunRangeSubsystem`'s rig) stay off.
- Powers and machines moved from Caps Lock to Insert.
- Melee works in first person with the body's own swings; holds of its own for melee come later if sneed wants them.
