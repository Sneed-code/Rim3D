"""Art step `astra-gun-sounds`: put the gun sounds Astra made (sneed 2026-12-15, docs/plans/gun-remake.md) into the game.

  python tools/astra_guns/install_sounds.py <Rim3D_Codex folder>

Astra's three sound jobs (<codex>/_backlog/Guns_Sounds_A, _B and _Shared, finished = DONE.txt) hold one folder per
cue, <Cue>/<Cue>_01.wav ... (48 kHz 16-bit PCM). Every cue goes to
game/Content/ThirdParty/Sounds/astra/AG_<Cue>/<n>.wav (not in Git), where SoundSubsystem reads a cue's files. The
game plays the ones data/defs/SoundCues/GunsAstra.json names (the shot, its distant version and its outdoor tail);
GunsAstraActions.json names the reloads' (gun_reloads.py writes it, docs/design/reloading.md); the rest (casings by
surface, dry fire) wait there. The "AG_" prefix keeps
them apart from the old cues of the same name, whose files would otherwise mix in.
"""
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SETS = ["Guns_Sounds_A", "Guns_Sounds_B", "Guns_Sounds_Shared"]
OUT = ROOT / "game/Content/ThirdParty/Sounds/astra"


def same(a: Path, b: Path) -> bool:
    return b.exists() and a.stat().st_size == b.stat().st_size and int(a.stat().st_mtime) <= int(b.stat().st_mtime)


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    codex = Path(sys.argv[1])
    for name in SETS:
        job = codex / "_backlog" / name
        if not (job / "DONE.txt").exists():
            print(f"ASTRAGUNSOUNDS {name}: not finished, skipped")
            continue
        cues = copied = 0
        for folder in sorted(p for p in job.iterdir() if p.is_dir()):
            wavs = sorted(folder.glob(f"{folder.name}_*.wav"))
            if not wavs:
                continue
            cues += 1
            dst = OUT / f"AG_{folder.name}"
            for i, wav in enumerate(wavs, start=1):
                target = dst / f"{i}.wav"
                if not same(wav, target):
                    dst.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(wav, target)
                    copied += 1
            for extra in sorted(dst.glob("*.wav")):
                if int(extra.stem) > len(wavs):
                    extra.unlink()
        print(f"ASTRAGUNSOUNDS {name}: {cues} cues, {copied} file(s) copied")
    return 0


if __name__ == "__main__":
    sys.exit(main())
