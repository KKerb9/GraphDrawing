import json
import math
import subprocess
import tempfile
import unittest
from pathlib import Path

from gd_experiments import runTest, showEnergy


class FaRSolverTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.repo = Path(__file__).resolve().parents[1]
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.root = Path(temp.name)
        build = cls.root / "build"
        subprocess.run(["cmake", "-S", cls.repo, "-B", build], check=True)
        subprocess.run(["cmake", "--build", build], check=True)
        cls.binary = build / "graph_drawing"
        cls.dataset = cls.root / "graph.json"
        cls.dataset.write_text(json.dumps([
            {"name": "pair", "edges": [[0, 1]]},
            {"name": "single", "nodes": [0], "edges": []},
            {"name": "empty", "edges": []},
            {"name": "asym", "edges": [[0, 1], [1, 2], [0, 2], [1, 3]]},
            {"name": "isolated", "nodes": [0, 1], "edges": []},
        ]))

    def run_far(self, algo_flags, *, space="euclidean", border="default", graph="pair", initial="uniform", extra_flags=()):
        flags = [*extra_flags, "--graph", graph, "--dataset", str(self.dataset), "--algo", "far",
                 "--space", space, "--borderPolicy", border, "--initial-placement", initial,
                 "--debugLayout", "--storeInitial", "--seed", "42",
                 "--output", str(self.root / "result.json")]
        return runTest(self.repo, flags, algoFlags=algo_flags, binary=self.binary,
                       borderFlags=["--S", "4,4"] if border == "poly" else None).iloc[0]

    def result(self, *args, **kwargs):
        row = self.run_far(*args, **kwargs)
        self.assertEqual(row.returnCode, 0, row.stderr)
        return json.loads(Path(row.jsonPath).read_text())

    def test_explicit_and_implicit_default(self):
        for space in ("euclidean", "hyperbolic"):
            for border in ("default", "poly"):
                with self.subTest(space=space, border=border):
                    implicit = self.result(["--I", "3"], space=space, border=border)
                    explicit = self.result(["--solver", "default", "--I", "3"], space=space, border=border)
                    self.assertEqual(explicit, implicit)

    def test_last_iteration_forces(self):
        # The uniform pair starts ten units apart. The first step moves each endpoint by one.
        data = self.result(["--I", "2"])
        self.assertEqual(data["initialCoords"], [[-5, 0], [5, 0]])
        self.assertAlmostEqual(data["T"], 0.85)
        for vertex, sign in enumerate((1, -1)):
            self.assertEqual(data["layoutDisp"][vertex], {
                "repulsive": [-sign / 8, 0], "attractive": [sign * 64, 0],
                "disp": [sign * (64 - 1 / 8), 0],
            })

    def test_zero_iterations(self):
        data = self.result(["--I", "0"])
        self.assertEqual(data["initialNodes"], data["nodes"])
        self.assertIsNone(data["T"])
        self.assertIsNone(data["layoutDisp"])

    def test_energy_after_each_step(self):
        for solver, first_distance in (("default", 8), ("adam", 10 - 2 * 0.001 * 99.9 / (99.9 + 1e-8))):
            with self.subTest(solver=solver):
                row = self.run_far(["--solver", solver, "--I", "3"], extra_flags=["--saveEnergy"])
                self.assertEqual(row.returnCode, 0, row.stderr)
                data = json.loads(Path(row.jsonPath).read_text())
                points = showEnergy(row.to_frame().T, run=1)
                self.assertEqual(points, [tuple(p) for p in data["energyHistory"]])
                self.assertEqual([i for i, _ in points], [1, 2, 3])
                self.assertAlmostEqual(points[0][1], first_distance ** 3 / 3 - math.log(first_distance))
                self.assertEqual(points[-1][1], row.finalEnergy)

    def test_energy_history_stop_conditions(self):
        for solver in ("default", "adam", "lbfgs"):
            flags = ["--solver", solver, "--I", "0"]
            self.assertNotIn("energyHistory", self.result(flags))
            self.assertEqual(self.result(flags + ["--saveEnergy"])["energyHistory"], [])
        flags = ["--solver", "lbfgs", "--saveEnergy"]
        self.assertEqual(self.result(flags + ["--maxLineSearch", "1"])["energyHistory"], [])
        data = self.result(flags)
        stats = data["solverStats"]
        points = data["energyHistory"]
        self.assertEqual([i for i, _ in points], list(range(1, stats["acceptedSteps"] + 1)))
        self.assertEqual(points[-1][1], stats["finalEnergy"])
        self.assertEqual(stats, self.result(["--solver", "lbfgs"])["solverStats"])
        data = self.result(["--saveEnergy", "--I", "2"], initial="zero")
        self.assertEqual(data["energyHistory"], [[1, None], [2, None]])

    def test_adam_reference(self):
        # Float64 forces before step 36 from autograd of the FaR energy,
        # optimized by torch.optim.Adam or geoopt.optim.RiemannianAdam (Lorentz).
        expected = {
            "euclidean": [(98.45581307035, 98.45577095106), (237.90705978889, -237.63266422174),
                          (-237.90667821047, 139.30029846179), (-98.45619464877, -0.12340519111)],
            "hyperbolic": [(197.34362847886, 197.34279816581), (331.20608394389, -331.20460446707),
                           (-233.05916264739, 228.99063160433), (-99.20795260297, -95.13850816405)],
        }
        for space, forces in expected.items():
            with self.subTest(space=space):
                data = self.result(["--solver", "adam", "--I", "36"], space=space, graph="asym")
                self.assertIsNone(data["T"])
                for row, force in zip(data["layoutDisp"], forces, strict=True):
                    for actual, ref in zip(row["disp"], force, strict=True):
                        self.assertAlmostEqual(actual, ref, delta=1e-8)

    def test_adam_schedules(self):
        # The debug force on the fifth step sees the first four updates of a uniform pair.
        cosine = [0.2 + 0.8 * (1 + math.cos(math.pi * i / 4)) / 2 for i in range(5)]
        cases = [
            (["constant"], [1] * 5),
            (["timeDecay", "--s0", "10"], [math.sqrt(10 / (10 + i)) for i in range(5)]),
            (["cosine", "--minRatio", "0.2"], cosine),
            (["oneCycle", "--minRatio", "0.2", "--peakFraction", "0.5"], [0.2, 0.6, 1, 0.6, 0.2]),
        ]
        for options, factors in cases:
            with self.subTest(schedule=options[0]):
                distance, momentum, variance = 10.0, 0.0, 0.0
                for step, factor in enumerate(factors[:-1], 1):
                    force = distance ** 2 - 1 / distance
                    momentum = 0.9 * momentum + 0.1 * force
                    variance = 0.999 * variance + 0.001 * force ** 2
                    distance -= 2 * 0.1 * factor * (momentum / (1 - 0.9 ** step)) / (
                        math.sqrt(variance / (1 - 0.999 ** step)) + 1e-8)
                data = self.result(["--solver", "adam", "--lr", "0.1", "--I", "5", "--lrSchedule", *options])
                self.assertAlmostEqual(data["layoutDisp"][0]["disp"][0], distance ** 2 - 1 / distance)

    def test_adam_invalid_schedule_options(self):
        for options in (["--lrSchedule", "other"], ["--lrSchedule", "timeDecay", "--s0", "0"],
                        ["--lrSchedule", "cosine", "--minRatio", "1.1"],
                        ["--lrSchedule", "oneCycle", "--peakFraction", "1"], ["--s0", "50"]):
            with self.subTest(options=options):
                self.assertNotEqual(self.run_far(["--solver", "adam", *options]).returnCode, 0)

    def test_adam_poly_boundary(self):
        # Two isolated vertices move to opposite faces of the 4x4 box, k² = 8.
        for space in ("euclidean", "hyperbolic"):
            with self.subTest(space=space):
                data = self.result(["--solver", "adam", "--I", "2500"], space=space,
                                   border="poly", graph="isolated")
                force = 2 if space == "euclidean" else 8 * math.sqrt(5) / (2 * math.asinh(2))
                for row, sign in zip(data["layoutDisp"], (-1, 1), strict=True):
                    self.assertAlmostEqual(row["disp"][0], sign * force)
                    self.assertEqual(row["disp"][1], 0)

    def test_adam_zero_iterations(self):
        data = self.result(["--solver", "adam", "--I", "0"])
        self.assertEqual(data["initialNodes"], data["nodes"])
        self.assertIsNone(data["T"])
        self.assertIsNone(data["layoutDisp"])

    def test_lbfgs_pair_and_search_budget(self):
        for space in ("euclidean", "hyperbolic"):
            with self.subTest(space=space):
                flags = ["--solver", "lbfgs", "--history", "1"]
                row = self.run_far(flags, space=space)
                self.assertEqual(row.returnCode, 0, row.stderr)
                self.assertEqual(row.stopReason, "gradTol")
                self.assertAlmostEqual(row.finalEnergy, 1 / 3, places=10)
                self.assertEqual(row.gradientEvaluations, row.acceptedSteps + 1)
                self.assertGreater(row.energyEvaluations, row.gradientEvaluations)
                failed = self.result(flags + ["--maxLineSearch", "1"], space=space)
                self.assertEqual(failed["initialNodes"], failed["nodes"])
                self.assertIsNone(failed["layoutDisp"])
                self.assertEqual(failed["solverStats"]["stopReason"], "lineSearchFailed")
                self.assertEqual(failed["solverStats"]["energyEvaluations"], 2)

    def test_lbfgs_history_and_last_accepted_debug(self):
        for space in ("euclidean", "hyperbolic"):
            energies = []
            for limit in (1, 2, 5, 10):
                data = self.result(["--solver", "lbfgs", "--history", "2", "--I", str(limit)],
                                   space=space, graph="asym")
                stats = data["solverStats"]
                self.assertEqual(stats["acceptedSteps"], limit)
                self.assertEqual(stats["stopReason"], "iterationLimit")
                self.assertEqual(len(data["layoutDisp"]), 4)
                self.assertIsNone(data["T"])
                energies.append(stats["finalEnergy"])
            self.assertTrue(all(b < a for a, b in zip(energies, energies[1:])))

    def test_lbfgs_reference_energy(self):
        # Independent optima from LBFGS++ and Pymanopt on a product of four Poincare balls.
        for space, energy in (("euclidean", -0.207081134552248),
                              ("hyperbolic", -0.231998731567120)):
            row = self.run_far(["--solver", "lbfgs", "--gradTol", "1e-8"], space=space, graph="asym")
            self.assertEqual(row.stopReason, "gradTol")
            self.assertAlmostEqual(row.finalEnergy, energy, places=10)

    def test_lbfgs_initial_state(self):
        for space in ("euclidean", "hyperbolic"):
            row = self.run_far(["--solver", "lbfgs"], space=space, initial="zero")
            self.assertNotEqual(row.returnCode, 0)
            self.assertIn("uniform or random", row.stderr)
            for graph in ("empty", "single"):
                data = self.result(["--solver", "lbfgs"], space=space, graph=graph)
                self.assertEqual(data["solverStats"]["finalEnergy"], 0)
                self.assertEqual(data["solverStats"]["acceptedSteps"], 0)
                self.assertIsNone(data["layoutDisp"])

    def test_lbfgs_poly(self):
        data = self.result(["--solver", "lbfgs", "--I", "30", "--saveEnergy"],
                           graph="isolated", border="poly")
        energies = [e for _, e in data["energyHistory"]]
        self.assertTrue(energies)
        self.assertTrue(all(b <= a for a, b in zip(energies, energies[1:])))
        self.assertEqual(data["solverStats"]["stopReason"], "gradTol")
        # Two disconnected vertices repel until they reach opposite walls (box width 4).
        self.assertAlmostEqual(energies[-1], -8 * math.log(4))

    def test_lbfgs_options(self):
        zero = self.result(["--solver", "lbfgs", "--I", "0"])
        self.assertEqual(zero["solverStats"], dict(acceptedSteps=0, energyEvaluations=0,
                         gradientEvaluations=0, finalEnergy=None, stopReason="iterationLimit"))
        for flags, border in [(["--gradTol", "0"], "default"),
                              (["--solver", "lbfgs", "--history", "0"], "default")]:
            self.assertNotEqual(self.run_far(flags, border=border).returnCode, 0)

    def test_unknown_solver(self):
        row = self.run_far(["--solver", "other"])
        self.assertNotEqual(row.returnCode, 0)
        self.assertIn("expected default, adam or lbfgs", row.stderr)
