"""Art step `astra-gun-sounds`: put the gun sounds Astra made (sneed 2026-12-15, docs/plans/gun-remake.md) into the game.

  python tools/astra_guns/install_sounds.py <Rim3D_Codex folder>

Astra's three sound jobs (<codex>/_backlog/Guns_Sounds_A, _B and _Shared, finished = DONE.txt) hold one folder per
cue, <Cue>/<Cue>_01.wav ... (48 kHz 16-bit PCM). Every cue goes to
game/Content/ThirdParty/Sounds/astra/AG_<Cue>/<n>.wav (not in Git), where SoundSubsystem reads a cue's files. The
game plays the ones data/defs/SoundCues/GunsAstra.json names (the shot, its distant version and its outdoor tail);
GunsAstraActions.json names the reloads' (gun_reloads.py writes it, docs/design/reloading.md); the rest (casings by
surface, dry fire) wait there.

Weapon_Sounds_2 (sneed 2026-12-26, "sounds are great. get it to do all weapons") is Astra's newer work: one voice per
gun with its whole tail, reload actions, emplaced guns, blasts and fire. World_Sounds_4 (sneed 2026-12-27, "sounds we're
missing too") is everything else: engines, trains, machines, feet, clothes, water, menus (tools/astra_sounds). Their folders carry the cues' own names. Of two
sets with the same cue the later one in SETS is installed; the older files stay in their _backlog folder.
"""
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SETS = ["Guns_Sounds_A", "Guns_Sounds_B", "Guns_Sounds_Shared", "Weapon_Sounds_2", "Spell_Sounds_3", "Spell_Sounds_4", "World_Sounds_4", "Spell_Sounds_TimeStop", "Spell_Sounds_Surge", "Spell_Sounds_Roots", "Spell_Sounds_Blizzard", "Meteor_Sounds_1", "Psychic_Sounds_1", "Melee_Sounds_Parry", "Martial_Sounds_1", "Spell_Sounds_Wave"]
OWN_NAMES = {"Weapon_Sounds_2", "Spell_Sounds_3", "Spell_Sounds_4", "World_Sounds_4", "Spell_Sounds_TimeStop", "Spell_Sounds_Surge", "Spell_Sounds_Roots", "Spell_Sounds_Blizzard", "Meteor_Sounds_1", "Psychic_Sounds_1", "Melee_Sounds_Parry", "Martial_Sounds_1", "Spell_Sounds_Wave"}  # its folders are cue names as they stand; the others get "AG_"
OUT = ROOT / "game/Content/ThirdParty/Sounds/astra"


def same(a: Path, b: Path) -> bool:
    # copy2 keeps the time, so a file from another set is told apart by it even at the same length.
    return b.exists() and a.stat().st_size == b.stat().st_size and abs(a.stat().st_mtime - b.stat().st_mtime) < 0.01


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    codex = Path(sys.argv[1])
    chosen = {}  # cue -> (set, its files): the last finished set that has it
    for name in SETS:
        job = codex / "_backlog" / name
        if not (job / "DONE.txt").exists():
            print(f"ASTRAGUNSOUNDS {name}: not finished, skipped")
            continue
        for folder in sorted(p for p in job.iterdir() if p.is_dir()):
            wavs = sorted(folder.glob(f"{folder.name}_*.wav"))
            if wavs:
                chosen[folder.name if name in OWN_NAMES else f"AG_{folder.name}"] = (name, wavs)
    cues, copied = dict.fromkeys(SETS, 0), 0
    for cue, (name, wavs) in chosen.items():
        cues[name] += 1
        dst = OUT / cue
        dst.mkdir(parents=True, exist_ok=True)
        for i, wav in enumerate(wavs, start=1):
            if not same(wav, dst / f"{i}.wav"):
                shutil.copy2(wav, dst / f"{i}.wav")
                copied += 1
        for extra in sorted(dst.glob("*.wav")):
            if extra.stem.isdigit() and int(extra.stem) > len(wavs):
                extra.unlink()
    print("ASTRAGUNSOUNDS " + ", ".join(f"{name}: {n} cues" for name, n in cues.items() if n) + f"; {copied} file(s) copied")
    return 0


if __name__ == "__main__":
    sys.exit(main())
