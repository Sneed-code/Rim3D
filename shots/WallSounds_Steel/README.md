# WallSounds_Steel

**Rim3D · 13 cues · 57 original mono WAVs · 68.376 seconds**

Open [preview.html](preview.html) locally after extraction to play individual takes or a sequence. Escape stops playback. For a quick comparison, try Bullet 2 and 3 to hear the difference between an edge strike and a more open panel. Then play take 3 in Dirt, Stone, Metal and Wood to hear the same 18.8 kg fragment land on four surfaces.

[Contact sheet](contact_sheet.jpg) · [Sound manifest](sounds.json) · [Audio kit index](kit.json) · [Checks by file](verification.json)

The project brief specifies a sound bank and explicitly excludes 3D geometry. All requested audio and analysis are complete. There is no mesh, GLB or Blender dependency. The sounds have been checked as standalone PCM assets. In-game attenuation, concurrency, spatialization and mix levels remain up to the game project.

## Cue guide

Each name opens its spectrogram. Take numbering begins at 1. Paths in both JSON files are relative to this folder.

| Cue | Takes | Length (s) | What to listen for |
|---|---:|---:|---|
| [SteelWall_Bullet](spectrogram_SteelWall_Bullet.png) | 8 | 0.66–1.36 | Short pressure crack, a local ping and a darker whole-panel decay. Takes 2, 4 and 7 are near fasteners. |
| [SteelWall_Ricochet](spectrogram_SteelWall_Ricochet.png) | 4 | 0.77–0.97 | A glancing strike followed by a receding, fluttering whistle. |
| [SteelWall_Pierce](spectrogram_SteelWall_Pierce.png) | 4 | 0.91–1.01 | Heavy punch, a rapid series of shearing contacts and a low shudder. |
| [SteelWall_Blunt](spectrogram_SteelWall_Blunt.png) | 5 | 1.29–1.95 | Broad, heavy blow with a long low tail and loose fittings. |
| [SteelWall_Blade](spectrogram_SteelWall_Blade.png) | 4 | 1.00–1.21 | A ringing edge catches and drags across the surface. |
| [SteelWall_Tear](spectrogram_SteelWall_Tear.png) | 4 | 1.79–2.23 | The joint strains, rivets release and the plate folds back. The four takes have 4, 3, 2 and 5 pops respectively. |
| [SteelWall_Collapse](spectrogram_SteelWall_Collapse.png) | 3 | 2.23–3.13 | A joint gives way, corners strike in succession, then loose steel clatters and slides to rest. |
| [SteelWall_Creak](spectrogram_SteelWall_Creak.png) | 3 | 2.13–2.60 | A hanging sheet shifts its load in uneven catches and releases. |
| [SteelDebris_Dirt](spectrogram_SteelDebris_Dirt.png) | 4 | 0.31–0.41 | A muffled thump, soil grains and one small rebound. |
| [SteelDebris_Stone](spectrogram_SteelDebris_Stone.png) | 4 | 0.77–0.89 | A hard contact leaves the shard ringing through the bounce and skitter. |
| [SteelDebris_Metal](spectrogram_SteelDebris_Metal.png) | 4 | 1.15–1.37 | Both the fragment and the receiving metal floor vibrate. |
| [SteelDebris_Wood](spectrogram_SteelDebris_Wood.png) | 4 | 0.44–0.53 | A hollow plank knock and cavity thud under a short metal ring. |
| [SteelDebris_Small](spectrogram_SteelDebris_Small.png) | 6 | 0.68–1.34 | Groups of loose pins, bolts and shards bounce at shortening intervals. |

## How the sound was made

No recordings, downloaded sound effects or external impulse responses enter the signal chain. Seeded procedural sources make each take repeatable.

* **Panel.** The model uses 20 mm steel, density 7,850 kg/m³, Young’s modulus 205 GPa and Poisson ratio 0.29. The 3 m tall plates are 1, 2 or 3 m wide. Flexural stiffness is `D = E h³ / [12 (1 − ν²)]`. A simply supported plate gives `k² = π²[(m/w)² + (n/l)²]` and `f = k² √(D/ρh) / (2π)`. A high-frequency correction accounts approximately for shear and rotation. The strike location weights each mode by the mode shape. High modes are sampled more sparsely and decay sooner. Small offsets break ideal symmetry. Radiation weighting reduces the sub-bass.
* **Frame and fragments.** Free bending modes approximate a 50 mm square steel tube with an assumed 3 mm wall, plus smaller strips and pins. Each fragment combines bending in both axes, twist and mixed modes. Equal take numbers across the four landing surfaces use masses of 5.8, 10.5, 18.8 and 13.9 kg. Damping and the receiving surface change at contact.
* **Excitation and motion.** A finite contact force proportional to a half-sine raised to 1.5 produces a short pressure pulse through its derivative. Filtered noise adds roughness. Discrete asperity contacts and intermittent friction excite synthesized steel responses by convolution. Rebound intervals shrink. The ricochet pitch follows changing radial velocity with a sound speed of 343 m/s, plus flutter and spin decay.
* **Outdoor perspective.** An image-source ground reflection and two low-level filtered returns at 21–38 and 49–85 ms add space. The files keep a relatively close perspective for engine-controlled distance falloff. This is a reduced acoustic model with designed damping, contact strengths and timing. It does not predict absolute sound pressure.
* **Mastering.** Each take is trimmed after its decay, given a 30 ms raised-cosine fade, balanced within its cue with a smooth local gain envelope and normalized to −1 dBFS before PCM quantization. K-weighted loudness uses 400 ms blocks, 100 ms hops and absolute and relative gates. Clips under 400 ms receive measurement-only zero padding.

## Review and improvement pass

I compared the first render with published microphone measurements of plate impacts. [Takahagi, Yokoi and Nakai](https://doi.org/10.1250/ast.1.121) report how contact duration affects the frequency content of a struck steel plate. [Ross and Ostiguy](https://doi.org/10.1016/j.jsv.2006.09.016) distinguish the initial pressure pulse from subsequent ringing, with separation dependent on observation position. These were qualitative references from controlled experiments on thinner plates. The comparison used published measurements and descriptions only.

In the first Bullet set the first millisecond averaged **0.98 dB below** the following two milliseconds. The contact noise masked the separation between the transient and the ringing. I shortened the high-frequency burst, brought forward the pressure accent, delayed the panel and local ping slightly and lengthened the low modes. The same RMS comparison on final PCM puts the first millisecond **6.23 dB above** the next two. The shortest Bullet rose from 0.484 to 0.664 seconds. Near-fastener takes still die out sooner.

The initial creak had an overly regular motor-like pitch. I replaced its continuous harmonic drive with irregular releases into fixed resonances and brief squeals. I also split fragment modes to break up bell-like tones, shortened small-piece ringing and added a second balance pass after aligning unusually sharp inter-sample peaks. Blade loudness spread fell from 3.34 to 0.21 LU.

## Verification

All 57 files were read back from disk at 48,000 Hz, 16-bit mono PCM. All have different SHA-256 hashes. Peak level rounds to −1.00 dBFS on every take. The highest 4× interpolated peak measured −0.54 dBTP. Every attack crossed −40 dBFS within 0.44 ms. The loudest final 10 ms measured −84.9 dBFS RMS and every last sample is zero. The widest within-cue loudness range was 0.21 LU. Maximum normalized absolute cross-correlation over all lags within any cue was 0.422.

The spectrograms stack takes in numerical order and use a shared time scale within each cue. Frequency runs logarithmically from 35 Hz to 20 kHz. Color shows a common −86 to −12 dBFS magnitude range. The analysis blends 4,096, 1,024 and 256 sample Hann windows to resolve low modes and fast transients. The thin vertical mark at the end of each row indicates the file boundary. The 2,400 px wide contact sheet is JPEG quality 85.

## Rebuild

Tested with Python 3.13.15, NumPy 2.5.4, SciPy 1.18.1 and Pillow 12.3.0. Preview labels use Segoe UI and Consolas on Windows, with a DejaVu fallback. Run from this directory. Rendering replaces the generated files in this directory.

```powershell
.\run.ps1 build.py
.\run.ps1 verify.py --pack
```

The launcher keeps the helper process in the background and redirects output to `synthesis.log`. The equivalent Python entry points are `python -B build.py` and `python -B verify.py --pack`. The second command checks the catalog, audio and plots, updates `verification.json` and creates `WallSounds_Steel_SFX.zip`. Omit `--pack` to verify only.

* `steel.py` implements the physical sources, resonators and outdoor response.
* `cues.py` contains the event scores and seeds.
* `build.py` renders, masters and writes the manifest. Use `--check` to analyze existing WAVs and regenerate the plots. The optional `--first` switch reproduces the initial comparison audio and replaces existing WAVs. Run the default build and verification again afterward to restore the final bank.
* `previews.py` and `player.html.in` generate the plots, contact sheet, kit index and standalone player.
