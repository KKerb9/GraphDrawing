import json
import math
import subprocess
import tempfile
import unittest
from pathlib import Path

from gd_experiments import runTest


class SphericalTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.repo = Path(__file__).resolve().parents[1]
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.root = Path(tmp.name)
        build = cls.root / "build"
        args = ["cmake", "-S", cls.repo, "-B", build, "-DBUILD_TESTING=OFF"]
        cache = cls.repo / "build/_deps/nlohmann_json-install/share/cmake/nlohmann_json"
        if cache.is_dir():
            args.append("-Dnlohmann_json_DIR=" + str(cache))
        subprocess.run(args, check=True)
        subprocess.run(["cmake", "--build", build], check=True)
        cls.binary = build / "graph_drawing"

    def runSphere(self, n, f, *flags):
        path = self.root / "sphere.json"
        args = ["--dim", str(n), "--space", "spherical", f"--{f}d", "--seed", "42",
                "--output", str(path), *flags]
        row = runTest(self.repo, args, binary=self.binary).iloc[0]
        self.assertEqual(row.returnCode, 0, row.stderr)
        data = json.loads(path.read_text())
        self.assertEqual(data["dimension"], f)
        self.assertEqual(data["space"], "spherical")
        self.assertEqual(data["drawing_space"], "euclidean")
        self.assertEqual(data["projection"], "orthogonal")
        self.assertEqual(data["initial_placement"], "random")
        self.assertEqual(data["algo"], "random")
        for node in data["nodes"]:
            self.assertEqual(set(node), {"id", *"xyz"[:f]})
            for axis in "xyz"[:f]:
                self.assertLessEqual(abs(node[axis]), 50)
        return data

    def testProjection(self):
        for n, f in [(1, 2), (2, 2), (2, 3), (7, 3)]:
            with self.subTest(n=n, f=f):
                data = self.runSphere(n, f, "--storeInitial")
                pts = data["initialCoords"]
                self.assertEqual(len(pts), 5)
                self.assertEqual(len(data["nodes"]), len(pts))
                for p in pts:
                    self.assertEqual(len(p), n + 1)
                    self.assertAlmostEqual(math.hypot(*p), 1, places=14)
                cols = list(zip(*pts))[:f]
                scale = 100 / max(max(col) - min(col) for col in cols)
                for p, node in zip(pts, data["initialNodes"], strict=True):
                    for i, col in enumerate(cols):
                        expected = (p[i] - (max(col) + min(col)) / 2) * scale
                        self.assertAlmostEqual(node["xyz"[i]], expected, delta=5.001e-7)
                self.assertNotEqual(data["initialNodes"], data["nodes"])
                plain = self.runSphere(n, f, "--initial-placement", "random", "--projection", "orthogonal")
                self.assertNotIn("initialCoords", plain)
                self.assertEqual(data["nodes"], plain["nodes"])
                self.assertEqual(data["metrics"], plain["metrics"])

    def testSmallGraphs(self):
        path = self.root / "graphs.json"
        path.write_text(json.dumps([{"name": str(n), "edges": [], "nodes": list(range(n))}
                                    for n in (0, 1)]))
        for n in (0, 1):
            data = self.runSphere(2, 3, "--storeInitial", "--dataset", str(path), "--graph", str(n))
            self.assertEqual(len(data["nodes"]), n)
            self.assertEqual(len(data["initialCoords"]), n)
            if n:
                self.assertEqual(data["nodes"][0], {"id": 0, "x": 0, "y": 0, "z": 0})

    def testUnsupportedOptions(self):
        for flag, value in [("--initial-placement", "zero"), ("--initial-placement", "uniform"),
                            ("--algo", "far"), ("--borderPolicy", "poly"), ("--projection", "identity"),
                            ("--projection", "poincare"), ("--projection", "kleinOrthogonal"),
                            ("--projection", "kleinBestView"), ("--dim", "1")]:
            for args in [[flag, value, "--space", "spherical"], ["--space", "spherical", flag, value]]:
                with self.subTest(args=args):
                    p = subprocess.run([self.binary, *args, "--3d", "--output", self.root / "bad.json"],
                                       cwd=self.repo, input="", capture_output=True, text=True)
                    self.assertNotEqual(p.returncode, 0)
                    self.assertIn(flag, p.stderr)
                    self.assertNotIn("params", p.stderr)


if __name__ == "__main__":
    unittest.main()
