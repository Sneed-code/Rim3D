"""tools/simcheck/simcheck.py: what won't compile on the PC is found, what only the engine's stand-ins miss is not."""

import shutil
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "simcheck"))
import simcheck  # noqa: E402

THINGS = "namespace colony { struct Thing { int def = 0; }; struct COLONY_API Sim { const Thing& at(int) const; }; }\n"
API = "#ifdef COLONYSIM_API\n#define COLONY_API COLONYSIM_API\n#else\n#define COLONY_API\n#endif\n"
LINKS = """namespace colony {
struct COLONY_API Open { int fine() const; static int also; };
struct Shut {
    Shut() = default;
    explicit Shut(int);
    COLONY_API int fine() const;
    int here() const { return 1; }
    int below() const;
    int count() const;
    int count(int) const;
    static int number;
    static constexpr int kSize = 3;
    virtual int pure() const = 0;
    int through() const { return count(); }
    int further() const { return through(); }
    friend int beside(const Shut&);
};
inline int Shut::below() const { return 2; }
COLONY_API int fineToo();
int alone(int);
template <class T> int any(T) { return 1; }
}
"""
GOOD = '''#include "Shared.h"
#include "Components/StaticMeshComponent.h"
#include "ColonySim/Things.h"
int32 Look(const colony::Sim& Sim, UStaticMeshComponent* Mesh)
{
	Mesh->SomethingTheStandInHasNot();
	return Sim.at(1).def + SHARED_NUMBER;
}
'''


@unittest.skipUnless(shutil.which("clang++"), "no clang++ here")
class SimCheck(unittest.TestCase):
    def faults(self, code, things=THINGS):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for path, text in (("game/Source/Rim3D/Shared.h", "#pragma once\n#define SHARED_NUMBER 3\n"), ("game/Source/Rim3D/Look.cpp", code),
                               ("game/Plugins/ColonySim/Source/ColonySim/Public/ColonySim/Things.h", "#pragma once\n" + API + things)):
                (root / path).parent.mkdir(parents=True, exist_ok=True)
                (root / path).write_text(text, encoding="utf-8")
            return simcheck.check(root, say=lambda _: None)

    def test_only_the_engine_is_missing(self):
        self.assertEqual(self.faults(GOOD), [])

    def test_a_member_the_sim_has_not(self):
        found = self.faults(GOOD.replace(".def", ".stuff"))
        self.assertEqual([(f, n) for f, n, _ in found], [("game/Source/Rim3D/Look.cpp", 7)])
        self.assertIn("'colony::Thing'", found[0][2])

    def test_a_macro_without_its_header(self):
        found = self.faults(GOOD.replace('#include "Shared.h"\n', "\n"))
        self.assertEqual([n for _, n, _ in found], [7])

    def test_a_function_of_the_file_itself_that_a_change_took_out(self):
        found = self.faults(GOOD.replace("SHARED_NUMBER", "LookAction(3)"))
        self.assertEqual([n for _, n, _ in found], [7])

    def test_a_sim_header_that_is_not_included(self):
        self.assertTrue(self.faults(GOOD.replace('#include "ColonySim/Things.h"\n', "\n")))

    def test_a_sim_type_where_another_is_wanted(self):
        """abilities().find(View.ability) in the martial moves (last pack, 2026-12-31): a DefId given to a search by name."""
        things = "struct Num { int value = 0; };\nclass COLONY_API Book {\npublic:\n  int find(const std::string& name) const;\n};\n"
        code = '#include "ColonySim/Things.h"\nint32 Look(const colony::Book& B, const colony::Num& N) { return B.find(N); }\n' \
               'int32 Fine(const colony::Book& B, const std::string& N) { return B.find(N); }\n'
        found = self.faults(code, "#include <string>\n" + LINKS.replace("struct COLONY_API Open", things + "struct COLONY_API Open", 1))
        self.assertEqual([n for _, n, _ in found], [2], found)

    def test_a_call_of_our_own_with_the_wrong_number(self):
        """TerrBuildChunkMeshes (world, 2026-12-26 to 2027-01-02): one branch took a parameter out, the other brought a new call with it."""
        code = "namespace { void Own(int32 A, const FVector& B) {} }\nvoid Good() { Own(1, FVector()); }\nvoid Long() { Own(1, FVector(), 2); }\n" \
               "void Short() { Own(1); }\nvoid Engine() { SetNothingKnown(1, 2, 3, 4); }\n"
        self.assertEqual([n for _, n, m in self.faults(code) if "Own" in m], [3, 4])

    def test_what_the_game_cannot_link(self):
        """Things::count() in the colony view's test: it compiled here and failed the playtest pack's PC build (2026-12-27)."""
        lines = {"S.count()": True, "S.count(1)": True, "colony::Shut::number": True, "S.through()": True, "S.further()": True, "colony::alone(1)": True,
                 "S.fine()": False, "S.here()": False, "S.below()": False, "colony::Shut::kSize": False, "S.pure()": False, "O.fine()": False,
                 "colony::Open::also": False, "colony::fineToo()": False, "colony::any(1)": False}
        code = '#include "ColonySim/Things.h"\n' + "".join(
            f"int32 Look{i}(const colony::Shut& S, const colony::Open& O) {{ return {x}; }}\n" for i, x in enumerate(lines))
        found = self.faults(code, LINKS)
        self.assertEqual(sorted({n for _, n, _ in found}), [i + 2 for i, bad in enumerate(lines.values()) if bad], found)
        self.assertIn("colony::Shut::count has no COLONY_API", found[0][2])
        self.assertIn("which calls", next(m for _, n, m in found if n == 5))


if __name__ == "__main__":
    unittest.main()
