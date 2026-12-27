# a35xyd: calling your own horse, raptor or motorcycle (12-27)

On `mks6fz-people`. No PR: for the last pack. Design: docs/design/mount-calls.md.

- Never compiled in Unreal, never seen in the game. New Unreal files: MountCallSubsystem.h/.cpp; small changes in KeyBindings, SimSubsystem
  (Submit), PanelsSubsystem (alert), SmokeTestRiding (phase `riding_call`, record only).
- Saves: `aircraft` 5 to 6, new section `mountCalls` 1. A pack that has its own `aircraft` 6 must give one of them 7.
- New enum values at the end: `EventType::MountCall`, `ERim3DAction::CallMount` (default Period), command `MountCallCommand` last in the list.
- New sound: `Player_Whistle` (freesound 551960, CC0), fetched by the usual sound step; without it a tone plays.
- Smoke: `riding`.

Look at on the PC: the horse's gait and feet as it comes and brakes; the motorcycle upright and its engine heard with nobody on it; whether
it ever appears in view; the list while `.` is held.
