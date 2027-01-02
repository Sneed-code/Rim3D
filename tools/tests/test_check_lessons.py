"""Tests for tools/check_lessons.py: each old mistake is found in a small made-up game, the right way of writing it is not."""

import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import check_lessons  # noqa: E402

SIM = "game/Plugins/ColonySim/Source/ColonySim/"


class CheckLessons(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, rel, text):
        path = Path(self.tmp.name) / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def codes(self):
        return [(Path(f).name, line, code) for f, line, code, _ in check_lessons.Lessons(self.tmp.name).run()]

    def test_shared_pool(self):
        self.write("game/Source/Rim3D/A.cpp", "// Async(EAsyncExecution::ThreadPool, X)\nauto A = Async(EAsyncExecution::ThreadPool, X);\n"
                                              "auto B = Async(EAsyncExecution::Thread, X);\nauto C = RimWork::Run(X);\n")
        self.assertEqual(self.codes(), [("A.cpp", 2, "shared-pool")])

    def test_merge_marker(self):
        self.write("game/Source/Rim3D/A.cpp", '#include "A.h"\n||||||| 15d585912\n#include "B.h"\n// ======= a line of our own\n')
        self.assertEqual(self.codes(), [("A.cpp", 2, "merge-marker")])

    def test_long_text(self):
        self.write("game/Source/Rim3D/A.cpp", 'auto A = R"HLSL(' + "a" * 15000 + ')HLSL"\nR"HLSL(' + "b" * 15000 + ')HLSL";\nauto B = R"(' + "c" * 16500 + ')";\n')
        self.assertEqual(self.codes(), [("A.cpp", 3, "long-text")])

    def test_lost_include(self):
        self.write("tools/known_includes.txt", "Components/LineBatchComponent.h\nEngine/World.h\n")
        use = "void F(ULineBatchComponent* Into)\n{\n\tInto->DrawLine();\n}\n"
        self.write("game/Source/Rim3D/A.cpp", '#include "Engine/World.h"\n' + use)
        self.write("game/Source/Rim3D/B.cpp", '#include "Components/LineBatchComponent.h"\n' + use)
        self.write("game/Source/Rim3D/Lines.h", '#include "Components/LineBatchComponent.h"\n')
        self.write("game/Source/Rim3D/C.cpp", '#include "Lines.h"\n' + use)
        self.write("game/Source/Rim3D/D.cpp", "void F(ULineBatchComponent* Into)\n{\n\tG(Into);\n}\n")  # passed on only
        self.assertEqual(self.codes(), [("A.cpp", 2, "lost-include")])

    def test_clip_rate(self):
        self.write("game/Source/Rim3DEditor/A.cpp", "Controller.SetFrameRate(FFrameRate(30, 1), false);\nController.SetFrameRate(FFrameRate(PerSecond, 1), false);\n")
        self.assertEqual(self.codes(), [("A.cpp", 2, "clip-rate")])

    def test_early_package(self):
        head = "namespace\n{\n\tUThing* Make(UThing* Of)\n\t{\n"
        self.write("game/Source/Rim3DEditor/A.cpp", head + "\t\tUPackage* const Package = CreatePackage(*Name);\n\t\tif (UThing* Parent = Make(Of->Parent))\n"
                                                    "\t\t{\n\t\t\tCopy(Of, Package);\n\t\t}\n\t}\n}\n")
        self.write("game/Source/Rim3DEditor/B.cpp", head + "\t\tif (UThing* Parent = Make(Of->Parent))\n\t\t{\n\t\t\tUPackage* const Package = CreatePackage(*Name);\n"
                                                    "\t\t\tCopy(Of, Package);\n\t\t}\n\t}\n}\n")
        self.assertEqual(self.codes(), [("A.cpp", 5, "early-package")])

    def test_const_sim(self):
        self.write("game/Source/Rim3D/A.cpp", "void F()\n{\n\tcolony::Sim& S = *Bridge.GetSim();\n\tconst colony::Sim& T = *Bridge.GetSim();\n"
                                              "\tcolony::Sim* U = const_cast<colony::Sim*>(Bridge.GetSim());\n}\n")
        self.assertEqual(self.codes(), [("A.cpp", 3, "const-sim")])

    def test_town_compile_faults(self):  # 2026-12-30: each stopped the PC's compile
        self.write("tools/known_types.txt", "UPoseable\nAActor\nFName\n")
        self.write("game/Source/Rim3D/Gui.cpp", "void F()\n{\n\tDraw->AddRect(A, B, C, 3.0f * S, 0, (On ? 2.0f : 1.0f) * S);\n\tDraw->PathStroke(IM_COL32(0, 0, 0, 90), 0, 3.5f);\n"
                   "\tDraw->AddRect(A, B, C, 3.0f, 1.5f, 0);\n\tDraw->PathStroke(IM_COL32(0, 0, 0, 90), 3.5f);\n\tDraw->AddPolyline(P, 6, C, 1.0f, ImDrawFlags_Closed);\n}\n")
        self.write("game/Source/Rim3D/Drop.cpp", "void F()\n{\n\tR.registry().get_or_emplace<colony::Colonist>(V);\n\t(void)R.get_or_emplace<colony::Colonist>(V);\n"
                   "\tbool Any =\n\t\tR.any_of<int>(V);\n\tauto& C = R.get_or_emplace<int>(V);\n}\n")
        self.write("game/Source/Rim3D/Weak.h", "class UPoseable;\nclass APiece : public AActor\n{\n\tvoid Add(UPoseable* Mesh, FName Bone) { Bones.Add({Mesh, Bone}); }\n"
                   "\tvoid Keep(UPoseable* Mesh) { Meshes.Add(Mesh); }\n\tstruct FBone { TWeakObjectPtr<UPoseable> Mesh; FName Name; };\n\tTArray<TObjectPtr<UPoseable>> Meshes;\n};\n")
        self.write("game/Source/Rim3D/Name.cpp", "class USimPawns {};\nvoid F()\n{\n\tG<USimPawns>();\n\tG<UPawns>();\n}\n")
        found = [c for c in self.codes() if c[2] in ("imgui-order", "dropped-result", "weak-in-header") or c[0] == "Name.cpp"]
        self.assertEqual(sorted(found), [("Drop.cpp", 3, "dropped-result"), ("Gui.cpp", 3, "imgui-order"), ("Gui.cpp", 4, "imgui-order"),
                                         ("Name.cpp", 5, "unknown-type"), ("Weak.h", 4, "weak-in-header")])

    def test_deaf_look(self):  # boats, 2026-12-31: the player looked into the forest, no water to cast in
        self.write("game/Source/Rim3D/SmokeTestA.cpp", "void F()\n{\n\tPC->SetControlRotation(R);\n\tBody->Look(1.0f, 2.0f);\n}\n")
        self.write("game/Source/Rim3D/Pawn.cpp", "void F()\n{\n\tPC->SetControlRotation(R);\n}\n")
        self.assertEqual(self.codes(), [("SmokeTestA.cpp", 3, "deaf-look")])

    def test_view_reset(self):  # the crash in insectlair, 2026-12-31
        call = '\tPC->ConsoleCommand(TEXT("r.ResetViewState"));\n'
        self.write("game/Source/Rim3D/A.cpp", "void F()\n{\n" + call + "}\n")
        self.write("game/Source/Rim3D/B.cpp", "void F()\n{\n\tFlushRenderingCommands();\n" + call + "}\n")
        self.assertEqual(self.codes(), [("A.cpp", 3, "view-reset")])

    def test_hidden_eye(self):  # the black insect lair, 2026-12-31
        made = "void F()\n{\n\tHolder = World->SpawnActor<AActor>(AActor::StaticClass());\n\tPicture = NewObject<UPostProcessComponent>(Holder);\n"
        self.write("game/Source/Rim3D/A.cpp", made + "}\n")
        self.write("game/Source/Rim3D/B.cpp", made + "\tUInsectLairSubsystem::KeepWithLair(Holder);\n}\n")
        self.assertEqual(self.codes(), [("A.cpp", 4, "hidden-eye")])

    def test_member_faults(self):  # more's first PC build, 2026-12-31
        self.write("game/Source/Rim3D/A.cpp", "struct FState\n{\n\tFPops Pops;\n\tfloat Age = 0.0f;\n\tFPops Pops;\n};\n")
        self.write("game/Source/Rim3D/B.cpp", "struct FNode\n{\n\tint32 Open = 0;\n\tvoid F() { Plant.go(); }\nprivate:\n\tcolony::FootPlant Plant;\n};\n"
            "void FNode::G()\n{\n\tFNode Other;\n\tOther.Plant.go();\n}\nstruct FProxy\n{\n\tFNode Layer;\n\tint32 Read() { return Layer.Open + Layer.Plant.steps(); }\n};\n")
        self.assertEqual(self.codes(), [("A.cpp", 5, "twice-member"), ("B.cpp", 16, "private-member")])

    def test_folded_max(self):  # PawnRest.cpp, 2026-12-31
        rest = "\tfor (int32 I = 0; I < N; ++I) { Least = 1.0; }\n\tAdd(static_cast<float>(Least));\n}\n"
        self.write("game/Source/Rim3D/A.cpp", "void F()\n{\n\tdouble Least = TNumericLimits<double>::Max();\n" + rest)
        self.write("game/Source/Rim3D/B.cpp", "void F()\n{\n\tdouble Least = static_cast<double>(TNumericLimits<float>::Max());\n" + rest)
        self.assertEqual(self.codes(), [("A.cpp", 3, "folded-max")])

    def test_const_base(self):  # SmokeTestNewGame.cpp, 2026-12-31
        self.write("game/Source/Rim3D/A.cpp", "void F()\n{\n\tconst UMaterialInterface* Worn = M;\n\tG(Worn->GetBaseMaterial());\n}\n")
        self.write("game/Source/Rim3D/B.cpp", "void F()\n{\n\tUMaterialInterface* Worn = M;\n\tG(Worn->GetBaseMaterial());\n}\n")
        self.assertEqual(self.codes(), [("A.cpp", 4, "const-base")])

    def test_world_subsystem(self):
        self.write("game/Source/Rim3D/A.h", "class UBridge : public UTickableWorldSubsystem {};\nclass UOptions : public UGameInstanceSubsystem {};\n")
        self.write("game/Source/Rim3D/A.cpp", "void F()\n{\n\tGameInstance->GetSubsystem<UBridge>();\n\tGetWorld()->GetSubsystem<UBridge>();\n"
                                              "\tGetGameInstance()->GetSubsystem<UOptions>();\n\tGetWorld()->GetSubsystem<UOptions>();\n}\n")
        self.assertEqual(self.codes(), [("A.cpp", 3, "world-subsystem"), ("A.cpp", 6, "world-subsystem")])

    def test_new_include(self):
        self.write("tools/known_includes.txt", "CoreMinimal.h\n")
        self.write("game/Source/Rim3D/Own.h", "#pragma once\n")
        self.write("game/Source/Rim3D/A.cpp", '#include "CoreMinimal.h"\n#include "Own.h"\n#include "Animation/AnimSlotNode.h"\n')
        self.assertEqual(self.codes(), [("A.cpp", 3, "new-include")])

    def test_no_api(self):
        self.write(SIM + "Public/ColonySim/Film.h", "namespace colony {\nstruct Film {\n    const Voice* speaker(int id) const;\n"
                                                    "    COLONY_API const std::vector<int>& cues(int a) const;\n    COLONY_API int lines() const;\n    int parts() const { return 1; }\n};\n"
                                                    "int filmLength(int a);\nCOLONY_API int filmCount(int a);\n}\n")
        self.write(SIM + "Private/Film.cpp", "const Voice* Film::speaker(int id) const {\n}\nint Film::lines() const {\n}\n"
                                             "const std::vector<int>& Film::cues(int a) const {\n}\n"
                                             "int filmLength(int a) {\n}\nint filmCount(int a) {\n}\n")
        self.write("game/Source/Rim3D/A.cpp", "void F()\n{\n\tFilm.speaker(1);\n\tFilm.lines();\n\tFilm.parts();\n\tcolony::filmLength(1);\n"
                                              "\tcolony::filmCount(1);\n\tFilm.cues(1);\n}\n")
        self.assertEqual(self.codes(), [("A.cpp", 3, "no-api"), ("A.cpp", 6, "no-api")])

    def test_live_list(self):
        self.write("game/Source/Rim3D/A.cpp", """void F(colony::Sim& Sim)
{
\tconst auto& State = Sim.gatherings().state();
\tconst auto Copy = Sim.gatherings().state().book;
\tfor (const colony::Gathering& Each : State.book)
\t{
\t\tif (ImGui::Button("x")) { Submit(Each.id); }
\t}
\tfor (const colony::Gathering& Each : Copy)
\t{
\t\tif (ImGui::Button("x")) { Submit(Each.id); }
\t}
\tfor (const colony::Gathering& Each : State.book)
\t{
\t\tif (ImGui::Button("x")) { Submit(Each.id); break; }
\t}
}
""")
        self.assertEqual(self.codes(), [("A.cpp", 5, "live-list")])

    def test_smokes(self):
        self.write("data/defs/Things/A.json", '[{"defName": "Steel"}]')
        self.write("data/defs/Scenarios/A.json", '[{"defName": "Crashlanded"}]')
        self.write("tools/pcqueue/smoke_map.json", '{"rules": [{"smokes": ["boats"]}]}')
        self.write("game/Source/Rim3D/SmokeTest.h", "\tvoid BuildBoatsPhases();\n\tvoid BuildLairPhases();\n\tvoid BuildFeastPhases();\n")
        self.write("game/Source/Rim3D/SmokeTest.cpp", 'void S()\n{\n\tif (N == TEXT("boats"))\n\t{\n\t\tBuildBoatsPhases();\n\t}\n'
                                                      '\telse if (N == TEXT("lair"))\n\t{\n\t\tBuildLairPhases();\n\t}\n}\n')
        self.write("game/Source/Rim3D/SmokeTestBoats.cpp", """void USmokeTestSubsystem::BuildBoatsPhases()
{
\tOptions.Scenario = TEXT("CrashLandedTropics");
\tB->Submit(colony::SpawnThingCommand{"Steel", Here, 1});
\tB->Submit(colony::SpawnThingCommand{"Steal", Here, 1});
\tB->Submit(colony::StartStrategyRaidCommand{"Pirate", 300.0f, -1, "Attack", -1.0f});
\tPhase.WarmupSeconds = 1.0f;
\tPhase.MeasureSeconds = 0.5f;
}
""")
        self.write("game/Source/Rim3D/SmokeTestLair.cpp", "void USmokeTestSubsystem::BuildLairPhases()\n{\n\tMaxPhaseStep = 0.1f;\n"
                                                          "\tPhase.WarmupSeconds = 1.0f;\n\tPhase.MeasureSeconds = 0.5f;\n}\n")
        self.write("game/Source/Rim3D/SmokeTestFeast.cpp", "void USmokeTestSubsystem::BuildFeastPhases()\n{\n}\n")
        self.assertEqual(self.codes(), [("SmokeTestBoats.cpp", 3, "smoke-name"), ("SmokeTestBoats.cpp", 5, "smoke-name"),
                                        ("SmokeTestBoats.cpp", 6, "smoke-name"), ("SmokeTestBoats.cpp", 7, "short-phase"),
                                        ("SmokeTestFeast.cpp", 1, "smoke-map"), ("SmokeTestLair.cpp", 1, "smoke-map")])

    def test_control_at_start(self):
        early = "\tPhase.Setup = [=, this]()\n\t{\n\t\tif (!B->StartSim(Options)) { return; }\n\t\tB->Submit(colony::ControlPawnCommand{Rider});\n\t};\n"
        late = early.replace("ControlPawnCommand{Rider}", "ControlPawnCommand{}") + early.replace("B->StartSim(Options)", "B")
        head = "void USmokeTestSubsystem::BuildRidingPhases()\n{\n\tMaxPhaseStep = 0.1f;\n"
        self.write("game/Source/Rim3D/SmokeTestRiding.cpp", head + late + "}\n")
        self.assertNotIn("control-at-start", [c for _p, _l, c in self.codes()])
        self.write("game/Source/Rim3D/SmokeTestRiding.cpp", head + early + "}\n")
        self.assertIn(("SmokeTestRiding.cpp", 7, "control-at-start"), self.codes())

    def test_paused_order(self):
        head = "void USmokeTestSubsystem::BuildRidingPhases()\n{\n\tMaxPhaseStep = 0.1f;\n\tB->SetSpeed(0);\n\tB->Submit(colony::SpawnThingCommand{\"Wall\"});\n"
        self.write("game/Source/Rim3D/SmokeTestRiding.cpp", head + "\tB->StepOnce();\n}\n")
        self.assertNotIn("paused-order", [c for _p, _l, c in self.codes()])
        self.write("game/Source/Rim3D/SmokeTestRiding.cpp", head + "}\n")
        self.assertIn(("SmokeTestRiding.cpp", 5, "paused-order"), self.codes())

    def test_road_kinds(self):
        """`hud` wanted exactly five road kinds; atlas brought a sixth, the highway (PC, 2027-01-02)."""
        self.write("data/defs/Roads/Roads.json", '[{"defName": "Track", "type": "kind"}, {"defName": "Highway", "type": "kind"}, {"defName": "Asphalt", "type": "surface"}]')
        head = "void USmokeTestSubsystem::BuildHudPhases()\n{\n\tMaxPhaseStep = 0.1f;\n"
        self.write("game/Source/Rim3D/SmokeTestHud.cpp", head + "\tif (Sim->roads().kinds().size() != 5) { return; }\n}\n")
        self.assertIn(("SmokeTestHud.cpp", 4, "def-count"), self.codes())
        self.write("game/Source/Rim3D/SmokeTestHud.cpp", head + '\tstatic const TCHAR* const HudRoadKinds[] = {TEXT("Track")};\n}\n')
        self.assertIn(("SmokeTestHud.cpp", 4, "road-strip"), self.codes())
        self.write("game/Source/Rim3D/SmokeTestHud.cpp", head + '\tstatic const TCHAR* const HudRoadKinds[] = {TEXT("Track"), TEXT("Highway")};\n}\n')
        self.assertFalse({"def-count", "road-strip"} & {c for _p, _l, c in self.codes()})

    def test_menu_at_start(self):
        early = "\tPhase.Setup = [=, this]()\n\t{\n\t\tif (!B->StartSim(Options)) { return; }\n\t\tOrders()->SelectBuilding(TEXT(\"Wall\"));\n\t};\n"
        head = "void USmokeTestSubsystem::BuildRidingPhases()\n{\n\tMaxPhaseStep = 0.1f;\n"
        self.write("game/Source/Rim3D/SmokeTestRiding.cpp", head + early.replace("B->StartSim(Options)", "B") + "}\n")
        self.assertNotIn("menu-at-start", [c for _p, _l, c in self.codes()])
        self.write("game/Source/Rim3D/SmokeTestRiding.cpp", head + early + "}\n")
        self.assertIn(("SmokeTestRiding.cpp", 7, "menu-at-start"), self.codes())
        self.write("game/Source/Rim3D/SmokeTestRiding.cpp", head + early.replace('Orders()->SelectBuilding(TEXT("Wall"))', "Hud()->OpenTab(EHudTab::Colony)") + "}\n")
        self.assertIn(("SmokeTestRiding.cpp", 7, "menu-at-start"), self.codes())  # feasts, 2026-12-31

    def test_stale_sim(self):
        body = "bool UFenceSubsystem::Look() const\n{\n\tif (%s) { return false; }\n\treturn BuiltSim->map().width() > 0;\n}\n"
        self.write("game/Source/Rim3D/FenceSubsystem.cpp", body % "!BuiltSim")
        self.assertIn(("FenceSubsystem.cpp", 3, "stale-sim"), self.codes())
        self.write("game/Source/Rim3D/FenceSubsystem.cpp", body % "Bridge->GetSim() != BuiltSim || BuiltSim == nullptr")
        self.assertNotIn("stale-sim", [c for _p, _l, c in self.codes()])

    def test_step_edge(self):
        body = "void AWolf::Draw(const FView& Now, const FView* %s)\n{\n\tif (Now.stunned && !%s->stunned) { Fall(); }\n}\n"
        self.write("game/Source/Rim3D/Wolf.cpp", body % ("Before", "Before"))
        self.assertIn(("Wolf.cpp", 3, "step-edge"), self.codes())
        self.write("game/Source/Rim3D/Wolf.cpp", body % ("Since", "Since"))
        self.assertNotIn("step-edge", [c for _p, _l, c in self.codes()])
        eyes = "void AWolf::Draw(const FView& Now, const FView* %s)\n{\n\tif (!Now.looks.empty() && %s->looks.empty()) { Rear(); }\n}\n"
        self.write("game/Source/Rim3D/Wolf.cpp", eyes % ("Before", "Before"))
        self.assertIn(("Wolf.cpp", 3, "step-edge"), self.codes())

    def test_wrong_frame(self):
        body = ("void F()\n{\n\tMaxPhaseStep = 0.1f;\n\tconst float Passed = GetWorld()->GetDeltaSeconds();\n"
                "\tconst float Moved = FVector::Dist(At, State->Last);\n\t%s\n}\n")
        for bad in ("const float Allowed = 12.0f + 450.0f * Passed;", "if (Moved > 15.0f + 650.0f * GetWorld()->GetDeltaSeconds()) { Fail(); }",
                    "State->Fastest = FMath::Max(State->Fastest, FVector::Dist(At, State->Last) / Passed);",
                    "State->ClimberJump = FMath::Max(State->ClimberJump, FVector::Dist(At, State->Last) / static_cast<float>(Steps - State->ClimberStep + 1));"):
            self.write("game/Source/Rim3D/SmokeTestAir.cpp", body % bad)
            self.assertIn(("SmokeTestAir.cpp", 6, "wrong-frame"), self.codes(), bad)
        for good in ("const float Allowed = 12.0f + 450.0f * FMath::Max(Passed, State->LastPassed);", "State->Clock += Passed;",
                     "State->Yaw = FMath::Clamp(Want, -90.0f * Passed, 90.0f * Passed);",
                     "State->ClimberJump = FMath::Max(State->ClimberJump, FVector::Dist(At, State->Last) / static_cast<float>(FMath::Max(Span, State->ClimberSpan) + 1));"):
            self.write("game/Source/Rim3D/SmokeTestAir.cpp", body % good)
            self.assertNotIn("wrong-frame", [c for _p, _l, c in self.codes()], good)
        self.write("game/Source/Rim3D/SmokeTestHolsters.cpp", body % "const float Allowed = 12.0f + 450.0f * Passed;")
        self.assertNotIn("wrong-frame", [c for _p, _l, c in self.codes()])

    def test_bare_pawn(self):
        body = 'void F()\n{\n\tMaxPhaseStep = 0.1f;\n\tA->Who = Sim->things().spawn("Human", C);\n%s\tB->Submit(colony::SetLineageCommand{A->Who, "Harpy"});\n}\n'
        self.write("game/Source/Rim3D/SmokeTestAir.cpp", body % "")
        self.assertIn(("SmokeTestAir.cpp", 5, "bare-pawn"), self.codes())
        self.write("game/Source/Rim3D/SmokeTestAir.cpp", body % "\tGive<colony::PawnLooks>(A->Who);\n")
        self.assertNotIn("bare-pawn", [c for _p, _l, c in self.codes()])
    def test_slow_physics(self):
        head = "[/Script/Engine.PhysicsSettings]\nbSubstepping=True\nMaxSubstepDeltaTime=0.016667\nMaxSubsteps=16\n"
        self.write("game/Source/Rim3D/PhysicsClock.h", "constexpr float MaxFrameSeconds = 0.1f;\n")
        self.write("game/Config/DefaultEngine.ini", head + "\n[Other]\nMaxPhysicsDeltaTime=0.1\n")
        self.assertEqual(self.codes(), [("PhysicsClock.h", 1, "slow-physics")])
        self.write("game/Config/DefaultEngine.ini", head + "MaxPhysicsDeltaTime=0.100000\n\n[Other]\n")
        self.assertEqual(self.codes(), [])
        self.write("game/Config/DefaultEngine.ini", head.replace("=16", "=4") + "MaxPhysicsDeltaTime=0.1\n")
        self.assertEqual(self.codes(), [("PhysicsClock.h", 1, "slow-physics")])

    def test_the_game_is_clean(self):
        self.assertEqual(check_lessons.Lessons().run(), [])


if __name__ == "__main__":
    unittest.main()
