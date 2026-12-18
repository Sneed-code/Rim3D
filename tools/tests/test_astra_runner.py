"""run_astra.py must load and run (PR 661 dropped its constants and every Astra job failed in 10 s for a day)."""
import importlib.util
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
RUNNER = HERE.parent / "astra_backlog" / "run_astra.py"


def loadRunner():
    spec = importlib.util.spec_from_file_location("run_astra_under_test", RUNNER)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class AstraRunnerTest(unittest.TestCase):
    def test_constants_defined(self):
        m = loadRunner()
        for name in ("MODEL", "EFFORT", "MIN_CLI", "BELOW_NORMAL", "NO_WINDOW", "LEDGER_COLS"):
            self.assertTrue(hasattr(m, name), name)
        self.assertEqual(m.MODEL, "gpt-6.3-astra")
        self.assertEqual(m.EFFORT, "high")

    def test_ledger_and_report(self):
        m = loadRunner()
        with tempfile.TemporaryDirectory() as d:
            m.ROOT = Path(d)
            m.ledgerAdd({"job": "J", "model": m.MODEL, "effort": m.EFFORT, "started": "s", "ended": "e",
                         "minutes": 1, "tokens": 5, "exit": 0, "outputs": "a", "missing": ""})
            self.assertIn("J,gpt-6.3-astra", (Path(d) / "ledger.csv").read_text(encoding="utf-8"))
            m.main(["--report", "--root", d])

    def test_brief_gets_current_rules_once(self):
        m = loadRunner()
        rules = (HERE.parent / m.QUALITY_NAME).read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory() as d:
            work = Path(d)
            (work / "BRIEF.md").write_text("job text\n\n" + m.QUALITY_MARK + "\nold rules\n", encoding="utf-8")
            self.assertTrue(m.prepareBrief(work))
            text = (work / "BRIEF.md").read_text(encoding="utf-8")
            self.assertEqual(text.count(m.QUALITY_MARK), 1)
            self.assertNotIn("old rules", text)
            self.assertIn(rules.strip()[:200], text)
            self.assertIn("Cap: 5 passes", text)


if __name__ == "__main__":
    unittest.main()
