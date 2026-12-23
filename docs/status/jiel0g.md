# Motions for two fit any two bodies (2026-12-23)

sneed 12-23: some pawn-pawn animations look bad, bodies vary in size, "we need universal rules. cheap efficient applies to all".
Hug, cuddle, proposal, chat, argument and tending someone on the ground now carry over to any two heights and builds by one
rule: hands go to a named place on the other's body as drawn, the taller one stoops, eyes meet, heads stay clear, heavy
bodies stand a little further apart. Nothing is made per clip or per pair. Parts: sim (`PairFit`, `WorkMotions`, `SimMotions`),
data (`touches`, `closer` in Motions.json, found by `tools/mocap/pair/find_touches.py`), Unreal (`PawnActor::UpdatePairFit`,
`UMakeHumanAnimInstance::SetPairHand`/`SetHeadTip`, `FMakeHumanNeckNode`). Detail: `docs/design/pair-motions.md`.

Branch `claude/project-thread-jiel0g`, on top of `mks6fz-empire` (2c23d137): **to be packed into that group, no PR of its own.**

**Never compiled in Unreal, never seen in the game.** Shown only on MakeHuman bodies in cloud previews, which run the same C++
rule. Only Unreal can prove: which way the nod and the head's side tip go, palms on backs (hand bone turn), sleeves and
hair where arms lie on them, the medic's hands on a patient in a ragdoll pose.

**Tests:** all Linux and Windows parts and the replay compare pass on cb2554b9 (run 51211853119); only notes changed after.
