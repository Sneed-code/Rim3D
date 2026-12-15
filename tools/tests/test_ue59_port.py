import json
import os
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ue59"))
import port  # noqa: E402


class EngineCandidates(unittest.TestCase):
    def test_order_and_dedupe(self):
        launcher = {"InstallationList": [{"AppName": "UE_5.8", "InstallLocation": r"C:\Program Files\Epic Games\UE_5.8"},
                                         {"AppName": "UE_5.9", "InstallLocation": r"D:\Epic\UE_5.9"}]}
        c = port.portEngineCandidates("5.9", {"UE59_ROOT": r"E:\X"}, launcher, r"D:\Epic\UE_5.9\\")
        self.assertEqual(c[:2], [r"E:\X", r"D:\Epic\UE_5.9"])
        self.assertIn(r"C:\Program Files\Epic Games\UE_5.9", c)
        u = port.portEngineCandidates("5.9", {"USERPROFILE": r"C:\Users\me"})
        self.assertEqual(u[0], os.path.join(r"C:\Users\me", "Epic Games", "UE_5.9"))
        self.assertNotIn(r"C:\Program Files\Epic Games\UE_5.8", c)
        self.assertEqual(len(c), len({x.rstrip("\\").lower() for x in c}))


class Uproject(unittest.TestCase):
    def test_association_and_disable(self):
        text = json.dumps({"EngineAssociation": "5.8", "Plugins": [{"Name": "DLSS", "Enabled": True}]})
        p = json.loads(port.portUproject(text, "5.9", ["DLSS", "StreamlineCore"]))
        self.assertEqual(p["EngineAssociation"], "5.9")
        self.assertEqual({x["Name"]: x["Enabled"] for x in p["Plugins"]}, {"DLSS": False, "StreamlineCore": False})

    def test_real_uproject(self):
        up = Path(__file__).resolve().parents[2] / "game" / "Rim3D.uproject"
        p = json.loads(port.portUproject(up.read_text(encoding="utf-8"), "5.9"))
        self.assertEqual(p["EngineAssociation"], "5.9")
        self.assertEqual(len(p["Plugins"]), len(json.loads(up.read_text(encoding="utf-8"))["Plugins"]))


LOG = r"""
[12/240] Compile [x64] Module.Rim3D.3.cpp
C:\Dev\Rim3D-ue59\game\Source\Rim3D\PawnActor.cpp(120): error C2039: 'Foo': is not a member of 'UBar'
C:\Dev\Rim3D-ue59\game\Source\Rim3D\PawnActor.cpp(120): error C2039: 'Foo': is not a member of 'UBar'
C:\Dev\Rim3D-ue59\game\Plugins\ImGui\Source\ImGui\Private\ImGuiModule.cpp(44): error C3861: 'GetX': identifier not found
C:\Dev\Rim3D-ue59\game\Source\Rim3DEditor\BlastArt.cpp(9): warning C4996: 'UOld::Thing': deprecated in 5.9. Use New.
C:\Dev\Rim3D-ue59\game\Plugins\DLSS\Source\DLSS\Private\DLSS.cpp(3): fatal error C1083: Cannot open include file
"""


class Errors(unittest.TestCase):
    def test_groups(self):
        g = port.portErrors(LOG)
        self.assertEqual(len(g["Rim3D (game)"]), 1)
        self.assertEqual(len(g["ImGui plugin"]), 1)
        self.assertEqual(len(g["DLSS plugin"]), 1)
        self.assertNotIn("Rim3DEditor (commandlets)", g)
        self.assertFalse(port.portBlamesDlss(g))
        self.assertEqual(len(port.portErrorFiles(g)), 3)

    def test_dlss_only(self):
        g = port.portErrors(LOG.splitlines()[-1])
        self.assertTrue(port.portBlamesDlss(g))
        self.assertFalse(port.portBlamesDlss({}))

    def test_deprecations(self):
        d = port.portDeprecations(LOG)
        self.assertEqual(len(d), 1)
        self.assertIn("C4996", d[0])


if __name__ == "__main__":
    unittest.main()
