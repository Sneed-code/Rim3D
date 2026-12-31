# The missing sounds: engines, trains, feet, water, menus, letters (2026-12-27)

sneed: "get it to do sounds we're missing too. good quality etc." Based on `mks6fz-frontier`. Design:
`docs/design/sound.md` "The whole world sounds".

- **Data:** 175 cues in `SoundCues/World.json`, new `visual.sound` slots on 44 def files (vehicles, craft, animals' feet,
  turrets, traps, benches, drugs, pods). `Smoke_Vent` is a loop now. `Aircraft_FanLoop` and `Drone_FanLoop` are gone (nothing used them).
- **Sim:** `Sound.cpp` (falls, clothes, drugs, letters, quests, motors, pods), tests in `SoundTests.cpp`.
- **Unreal:** new `WorldSoundsSubsystem` and `UiSounds`, `SoundSubsystem::HoldLoop`, a slider "Menus and letters".
  **Never compiled in Unreal**; uecheck and simcheck pass. `UiSounds.cpp` uses `imgui_internal.h` (written against ImGui 1.92).
- **To the PC:** unpack project file `9uah0v/World_Sounds_4.tar.gz` into `Rim3D_Codex\_backlog\`, then art step `astra-gun-sounds`.
  Without it the short sounds are beeps and the loops silent.
- **Listen for:** engines handing over from idle to pull, train wheels at slow speed, steps of herds not too loud, menu clicks
  not tiring, bodies hitting the ground in time with the fall (0.45 s).
- **Tests (12-27):** all but two pass. The two ("Preset buildings: on a slope", "one wired net") are the base's hospital and
  hangar, which `b34e3e1d6` on `mks6fz-frontier` is about; nothing here touches them.

## 2026-12-28, after sneed listened ("i guess sounds are fine")

Now stands on `mks6fz-frontier` 960109502, for the pack on top of it. `older` on 42 cues in `Cues.json`: a third of people, doors
and blows keep the recording they had before Astra's (`docs/design/sound.md` "The older recordings stay"). `SoundSubsystem.cpp`
(`PickClip`, `LoadCues`), `soundOlderTake` in `Sound.cpp` with a test. The older files come from the usual sounds art step;
nothing new for the PC. Not compiled in Unreal.
