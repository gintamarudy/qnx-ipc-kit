"""Host-side tests for qnx-ipc-kit. No SDP, no QEMU, no network needed.

Run:  python3 -m unittest discover -s tests -v
"""
import importlib.util
import json
import os
import subprocess
import sys
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CLI = os.path.join(REPO, "qnx-ipc-kit")


def load_cli():
    from importlib.machinery import SourceFileLoader
    loader = SourceFileLoader("qnx_ipc_kit", CLI)
    spec = importlib.util.spec_from_loader("qnx_ipc_kit", loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


class TestStats(unittest.TestCase):
    def setUp(self):
        self.cli = load_cli()

    def test_percentile(self):
        s = [1.0, 2.0, 3.0, 4.0]
        self.assertAlmostEqual(self.cli.percentile(s, 0.50), 2.5)
        self.assertAlmostEqual(self.cli.percentile(s, 0.0), 1.0)
        self.assertAlmostEqual(self.cli.percentile(s, 1.0), 4.0)
        self.assertEqual(self.cli.percentile([], 0.5), 0.0)

    def test_stats_report_schema(self):
        rep = self.cli.stats_report([10.0, 20.0, 30.0, 40.0, 50.0], "qemu")
        for key in ("tool", "target", "qnx_version", "service", "rounds",
                    "unit", "min", "p50", "p99", "max", "mean", "histogram_us"):
            self.assertIn(key, rep)
        self.assertEqual(rep["rounds"], 5)
        self.assertEqual(rep["min"], 10.0)
        self.assertEqual(rep["max"], 50.0)
        self.assertEqual(rep["p50"], 30.0)
        self.assertEqual(sum(rep["histogram_us"].values()), 5)

    def test_histogram_bands(self):
        rep = self.cli.stats_report([5.0, 15.0, 60.0, 20000.0], "qemu")
        h = rep["histogram_us"]
        self.assertEqual(h["<10"], 1)
        self.assertEqual(h["<25"], 1)
        self.assertEqual(h["<100"], 1)
        self.assertEqual(h[">=10000"], 1)


class TestCliCommands(unittest.TestCase):
    def run_cli(self, *args):
        return subprocess.run([sys.executable, CLI, *args],
                              capture_output=True, text=True, timeout=120)

    def test_help(self):
        r = self.run_cli("--help")
        self.assertEqual(r.returncode, 0)
        self.assertIn("bench", r.stdout)

    def test_subcommand_help(self):
        for cmd in ("doctor", "sim", "new", "build", "run", "bench",
                    "stop", "status"):
            r = self.run_cli(cmd, "--help")
            self.assertEqual(r.returncode, 0, cmd)

    def test_sim_json_schema(self):
        out = os.path.join(REPO, "tests", "sim-test.json")
        try:
            r = self.run_cli("sim", "-n", "50", "--json", out)
            self.assertEqual(r.returncode, 0, r.stderr)
            with open(out) as fh:
                rep = json.load(fh)
            self.assertEqual(rep["tool"], "qnx-ipc-kit")
            self.assertEqual(rep["target"], "host-sim")
            self.assertEqual(rep["rounds"], 50)
            self.assertGreater(rep["min"], 0)
            self.assertGreaterEqual(rep["p99"], rep["p50"])
            self.assertGreaterEqual(rep["max"], rep["p99"])
        finally:
            if os.path.exists(out):
                os.remove(out)

    def test_new_scaffolds(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            target = os.path.join(tmp, "demo-proj")
            r = self.run_cli("new", target)
            self.assertEqual(r.returncode, 0, r.stderr)
            for fn in ("ipc/server.c", "ipc/client.c", "ipc/Makefile",
                       "README.md"):
                self.assertTrue(os.path.isfile(os.path.join(target, fn)), fn)
            # second time must refuse (no clobbering)
            r = self.run_cli("new", target)
            self.assertNotEqual(r.returncode, 0)


if __name__ == "__main__":
    unittest.main()
