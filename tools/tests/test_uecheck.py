"""Tests for tools/uecheck.py on small made-up sources: each check fires where MSVC would and stays quiet where
main compiles (lambdas, smart pointers, parameters)."""

import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
try:
    import tree_sitter  # noqa: F401
    import tree_sitter_cpp  # noqa: F401
    HAVE = True
except ImportError:
    HAVE = False
import uecheck  # noqa: E402


@unittest.skipUnless(HAVE, "pip install tree-sitter tree-sitter-cpp")
class UeCheck(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        self.old = (uecheck.ROOT, uecheck.SRC, uecheck.SIM_INC)
        uecheck.ROOT, uecheck.SRC = root, root / "game" / "Source"
        uecheck.SIM_INC = root / "sim"
        self.write("sim/ColonySim/Sim.h", "namespace colony {\nclass Things;\nclass Sim {\npublic:\n"
                                          "    Things& things() { return *t_; }\n    Things* t_;\n};\n}\n")
        self.write("sim/ColonySim/Things.h", "namespace colony {\nclass Things {\npublic:\n    int spawn();\n};\n"
                                             "struct DefId { int v; };\n}\n")

    def tearDown(self):
        uecheck.ROOT, uecheck.SRC, uecheck.SIM_INC = self.old
        self.tmp.cleanup()

    def write(self, rel, text):
        p = Path(self.tmp.name) / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)

    def codes(self):
        return sorted((Path(f).name, line, code) for f, line, code, _ in uecheck.ucRun())

    def test_shadowing_like_msvc(self):
        self.write("game/Source/Rim3D/Foo.h", "#pragma once\nUCLASS()\nclass RIM3D_API UFoo : public UTickableWorldSubsystem\n"
                                              "{\n\tGENERATED_BODY()\n\tUPROPERTY()\n\tint32 Count = 0;\n};\n")
        self.write("game/Source/Rim3D/Foo.cpp", "\n".join([
            '#include "Foo.h"',
            "void UFoo::Tick(float Dt)",
            "{",
            "\tint32 Keys = 1;",
            "\tif (Dt > 0)",
            "\t{",
            "\t\tint32 Keys = 2;",  # 7: C4456
            "\t}",
            "\tint32 Count = 3;",  # 9: C4458 (own member)
            "\tauto L = [this](int32 Count) { return Count; };",  # 10: C4458 on a lambda parameter
            "\tauto M = [=]() { int32 Keys = 4; int32 Count = 5; return Keys + Count; };",  # 11: fine (lambda body)
            "\tfor (int32 Dt2 = 0; Dt2 < 2; ++Dt2) { }",
            "\tfor (int32 Dt2 = 0; Dt2 < 2; ++Dt2) { }",  # 13: fine (sibling scopes)
            "\tbool bInitialized = false;",  # 14: C4458 (UE base member, from uecheck_ue_members.json)
            "}",
            "void UFoo::Other(int32 Keys) { { int32 Keys2 = Keys; } }",
        ]) + "\n")
        self.assertEqual(self.codes(), [("Foo.cpp", 7, "C4456"), ("Foo.cpp", 9, "C4458"), ("Foo.cpp", 10, "C4458"),
                                        ("Foo.cpp", 14, "C4458")])

    def test_globals_of_other_files_in_the_module(self):
        self.write("game/Source/Rim3D/A.cpp", "namespace\n{\n\tconstexpr float Gap = 2.0f;\n\tvoid aHelp() {}\n}\n")
        self.write("game/Source/Rim3D/B.cpp", "void Bar()\n{\n\tfloat Gap = 1.0f;\n}\n")
        self.write("game/Source/Rim3DEditor/C.cpp", "void Baz()\n{\n\tfloat Gap = 1.0f;\n}\n")
        self.assertEqual(self.codes(), [("B.cpp", 3, "C4459")])

    def test_sim_includes(self):
        self.write("game/Source/Rim3D/Bad.cpp", '#include "ColonySim/Sim.h"\nvoid F(colony::Sim* S)\n{\n'
                                                "\tS->things().spawn();\n\tcolony::DefId D;\n}\n")
        self.write("game/Source/Rim3D/Good.h", '#pragma once\n#include "ColonySim/Things.h"\n')
        self.write("game/Source/Rim3D/Good.cpp", '#include "Good.h"\n#include "ColonySim/Sim.h"\n'
                                                 "void G(colony::Sim* S, colony::Things& T)\n{\n\tS->things().spawn();\n"
                                                 "\tcolony::DefId D;\n\tTSharedPtr<colony::Things, ESPMode::ThreadSafe> P;\n}\n")
        self.write("game/Source/Rim3D/Ptr.h", "#pragma once\nnamespace colony { class Things; }\n"
                                              "struct FHold { colony::Things* T; TUniquePtr<colony::Things> U; };\n")
        self.assertEqual(self.codes(), [("Bad.cpp", 4, "C2027-include"), ("Bad.cpp", 5, "C2027-include")])

    def test_unity_clash_and_braces(self):
        self.write("game/Source/Rim3D/A.cpp", "namespace\n{\n\tint32 Helper() { return 1; }\n}\n")
        self.write("game/Source/Rim3D/B.cpp", "static int32 Helper() { return 2; }\nvoid F() { if (1) { }\n")
        self.write("game/Source/Rim3D/C.cpp", 'void G() { const char* S = "}"; }\n')
        self.assertEqual(self.codes(), [("A.cpp", 3, "unity-clash"), ("B.cpp", 1, "unity-clash"), ("B.cpp", 2, "braces")])

    def test_name_only_another_lambda_declares(self):
        # 667: a merge moved Asset and Mesh into OnFrame, and Verify still used them (C2065 on the PC only).
        self.write("game/Source/Rim3D/A.cpp", """struct FPhase { int OnFrame; int Verify; };
int32 Global = 0;
struct FMarks { double Face(int P) const { return P; } double Nose(int P) const { return Face(P); } };
void USmoke::Build(FPhase& Phase)
{
\tPhase.OnFrame = [=, this]()
\t{
\t\tconst int32 Asset = Global;
\t\tFStaticMeshAttributes Attributes(Asset);
\t\tAttributes.Register();
\t\tfor (auto& [Key, Value] : Map) { Key += Value; }
\t};
\tPhase.Verify = [=, this]()
\t{
\t\tif (Asset > FMath::Max<int32>(Global, 1)) { }
\t};
}
void USmoke::Other() { int32 Face = 0; Face += Global; }
""")
        self.assertEqual(self.codes(), [("A.cpp", 15, "C2065")])

    def test_name_of_a_closed_block(self):
        # town, 2026-12-30: a merge used Colony after the block that declares it; an `enum class` value of that name hid it.
        self.write("game/Source/Rim3D/A.cpp", """enum class EWho : uint8 { Colony, Other };
void USmoke::Lines(int32 Place)
{
\tif (Place > 0)
\t{
\t\tconst int32 Colony = Place;
\t\tUse(Colony);
\t}
\tUse(Colony);
}
""")
        self.assertEqual(self.codes(), [("A.cpp", 9, "C2065")])

    def test_main_is_clean(self):
        uecheck.ROOT, uecheck.SRC, uecheck.SIM_INC = self.old
        self.assertEqual(uecheck.ucRun(), [])


if __name__ == "__main__":
    unittest.main()
