# fyqkme: the mechs' hum and spark loops play (2026-12-20)

sneed 2026-12-20 asked for the remade machines' looping sounds that never played (PR 649 left them defined but
unused). Unreal only: `ASimAnimalActor::UpdateMechLoops` holds each Astra machine's state loops from
`assets/mech_sounds.json` every frame they are wanted (`USoundSubsystem::HoldLoop`, so they fade out when not):
idle hum while awake, stunned buzz under an EMP or hack, dome hum while the dome is up, sparks / leak / fire as health
falls (the same steps as the `Fx_` damage points), and the disruptor's hack warble with static on its target. Only
within 60 m of the ears. Detail in docs/design/mech-warfare.md. The remnants phase of the animals smoke now fails an
awake Astra machine that holds no hum.

**The WAVs come from art step `astra-mechs`: on 2026-12-20 the main game folder had not run it yet (still at #678,
waiting for the line's batched update), so no Astra mech sound at all plays there until that update.**

No PR yet: branch only until the coordinator says the PR line is clear.
