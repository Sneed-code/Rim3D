# Moving the game to Unreal 5.9

sneed, 2026-12-15: "ue 5.9 has alot of new featuers some that might be useful like kimodo realistic wind etc. i wanna
get onto it asap." Unreal 5.9 shipped on 2026-12-10. The game is on 5.8.3 (`game/Rim3D.uproject` EngineAssociation
"5.8").

## The rule

**The game folder `C:\Dev\Rim3D` stays on 5.8 until a separate 5.9 copy builds and passes the full smoke set.**
Assets saved by 5.9 can't be opened by 5.8, so the 5.9 copy (`C:\Dev\Rim3D-ue59`) holds a real copy of `game\Content`
(robocopy /MIR /XJ), never a junction to the game folder's.

## Steps

1. **Trial build** (`python tools\ue59\port.py build`, a PC queue job): clone of the game folder at its HEAD,
   Content and ImGui copied, NVIDIA's 5.9 DLSS plugin added, EngineAssociation set to 5.9 in the copy only, Rim3DEditor
   compiled with 5.9. Results in `C:\Dev\Rim3D\game\Saved\ue59\`: `summary.json`, `errors.txt` (grouped by module:
   Rim3D, Rim3DEditor, ColonySim, ImGui, DLSS), `deprecations.txt`, `build.log`.
2. **Fixes on main that build on both engines.** Where an API differs, guard with `UE_VERSION_NEWER_THAN_OR_EQUAL(5, 9, 0)`
   (from `Misc/EngineVersionComparison.h`) so main keeps building on 5.8 while the copy tries 5.9
   (`port.py build --ref origin/<fix branch>`). Deprecation warnings are fixed in the same pass where cheap.
3. **Smokes** (`python tools\ue59\port.py smokes`, after the build job): smoke_map.json's `full` set run in the copy
   with 5.9 (the first start compiles all shaders, so it gets an hour).
4. **The switch**, one PR once the copy passes: EngineAssociation "5.9"; every tool that names `UE_5.8` (update.py,
   pcqueue/prtest.py, smoke.ps1, package.ps1, play*.bat, batch22_test.ps1, assets/manifest.json) reads the engine from
   the uproject instead, so later moves are a one-line change; DLSS plugin entry in the manifest. update.py then
   rebuilds the game folder with 5.9. **Keep 5.8 installed** and keep a dated zip-free backup of the game folder's
   Content (`C:\Dev\Rim3D-content-58`, a robocopy) for one week, so a rollback is a revert plus a copy back.
5. **New features, one thread each** (list below).

## Known risks

- **DLSS:** NVIDIA's only 5.9 plugin (8.9.1, 2026-11-24) is a beta for 5.9 Preview 2. The trial tries it; if it is the
  only thing that fails, the copy builds again with the DLSS and Streamline plugins off and the game uses TSR (it
  already falls back by itself, `GraphicsOptionsSubsystem.cpp`). Switching before NVIDIA's final 5.9 plugin means no
  DLSS or frame generation for a while: sneed decides.
- **ImGui** (VesCodes plugin, pinned commit): may need a newer commit or a small patch.
- **Experimental plugins we enable** (Mover, ChaosMover, Locomotor, MoverExamples, AnimationLayering,
  MovieSceneAnimMixer, GameplayInteractions, CurveExpression, DrawDebugLibrary): their APIs move between versions.
- **MetaHuman Character editor API** (Rim3DEditor's face commandlets) and RigLogic.
- 5.9 C++ changes from the release notes: `TEnumAsByte` only takes unscoped enums (we use none), `EnumClassFlags.h`
  functions only take enums, runtime editor delegates moved from UnrealEd to Engine, material graph classes moved to
  MaterialEditor (Rim3DEditor already depends on it), `SavePackage` errors warn instead of asserting, Python 3.13.
  Visual Studio 2022 17.14 or newer, MSVC 14.38+ (14.50 recommended), Windows SDK 10.0.22621+.

## 5.9 features worth a thread each (after the switch)

- **Guided Animation (GaiA, experimental) with NVIDIA Kimodo**: generates motion in Sequencer from a text prompt,
  a spline or key poses. A source of new clips (melee, carries, idles, mech moves) where hand-keyed clips failed.
- **Dynamic Wind (experimental)**: GPU bone simulation for skinned foliage with local gusts that blend back to ambient
  wind. Needs Shader Model 6, Nanite Foliage and wind data on the plant assets; would sit under our weather wind
  (#639) for trees and grass.
- **MetaHuman Markerless Motion Capture (beta)**: one performer from plain video, on Windows. Could replace the FlowHMR
  stock-video pipeline (docs/plans/animation.md).
- **MetaHuman Animator batch and agent access**: footage ingest and performance solving by script, for the lip sync plan.
- **Unreal MCP toolsets and external agents in the editor (experimental)**: Claude or Astra driving the editor
  directly instead of commandlets for some art steps.
- **Unreal Animation Framework (experimental)**: motion matching, choosers and layer stacks rebuilt; watch, don't adopt yet.
- **Nanite culling speed-up**: free, no asset changes.
