"""tools/simcheck/simcheck.py: what won't compile on the PC is found, what only the engine's stand-ins miss is not."""

import shutil
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "simcheck"))
import simcheck  # noqa: E402

THINGS = "namespace colony { struct Thing { int def = 0; }; struct Sim { const Thing& at(int) const; }; }\n"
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
    def faults(self, code):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for path, text in (("game/Source/Rim3D/Shared.h", "#pragma once\n#define SHARED_NUMBER 3\n"), ("game/Source/Rim3D/Look.cpp", code),
                               ("game/Plugins/ColonySim/Source/ColonySim/Public/ColonySim/Things.h", "#pragma once\n" + THINGS)):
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


if __name__ == "__main__":
    unittest.main()
