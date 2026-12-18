"""Check the GS tilt fitted and the split screen through both wiper sweeps."""
import json
import math
import unittest
from pathlib import Path

import numpy as np

import floating
from meshes import VEH, load_mesh, placed, vehicle


class GunnerBody(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.parts = {p["id"]: p for p in vehicle("gunner")["parts"]}

    def mesh(self, name):
        part = self.parts[name]
        return load_mesh(Path(VEH) / "gunner" / part["file"])

    def test_tilt_fitted(self):
        # Fleet checks skip leftOff. Fit the tilt to the bed just for this test.
        bed = ("hoops", "bedSideL", "bedSideR", "headboard", "tailgate")
        groups, pieces = floating.check([(dict(self.parts[k], leftOff=False), self.mesh(k)) for k in bed])
        self.assertGreater(pieces, 0)
        self.assertEqual(groups, [])

    def test_flat_headers(self):
        # The four painted box-section headers span the bed at the same height.
        verts, faces, tags = placed(self.mesh("hoops"), self.parts["hoops"])
        steel = verts[np.unique(faces[tags == "paint"])]
        for z in np.linspace(0.175, -2.275, 4):
            header = steel[(np.abs(steel[:, 2] - z) < 0.020) & (steel[:, 1] > 2.177)]
            self.assertTrue(np.any(header[:, 0] < -0.89) and np.any(header[:, 0] > 0.89), z)

    def test_windscreen(self):
        sheet = json.loads((Path(VEH) / "_wipers" / "wipers.json").read_text())
        rake = math.radians(14)
        normal = np.array([0.0, math.sin(rake), math.cos(rake)])
        sill = np.array([0.0, 1.636, 1.752])
        for side, sign in (("L", 1), ("R", -1)):
            with self.subTest(side=side):
                w = sheet["wiper_gunner_" + side]
                pane = "screen" + side
                self.assertEqual(w["pane"], pane)
                self.assertEqual(w["pivot"], self.parts["wiper" + side]["pivot"])
                np.testing.assert_allclose(w["axis"], normal, atol=0.0001)
                glass, _, _ = placed(self.mesh(pane), self.parts[pane])
                # Both faces of a 4 mm pane sit on the same rake as the spindle.
                depth = (glass - sill) @ normal
                self.assertLessEqual(abs(depth.max()), 0.0005)
                self.assertGreater(depth.min(), -0.0045)
                self.assertGreater(np.ptp(glass[:, 1]), 0.45)
                # Project the contact line onto the glass. The rubber seals take
                # 12 mm along each edge, with another 4 mm for the outer post.
                axis = np.array(w["axis"])
                park = np.array(w["park"])
                self.assertAlmostEqual(sign * w["sweepDeg"], 34.0)
                for angle in np.linspace(0, math.radians(w["sweepDeg"]), 171):
                    ray = math.cos(angle) * park + math.sin(angle) * np.cross(axis, park)
                    for radius in (w["bladeFrom"], w["reach"]):
                        point = w["pivot"] + radius * ray
                        x, y, _ = point - normal * ((point - sill) @ normal)
                        self.assertTrue(0.060 < sign * x < 0.854 and 1.648 < y < 2.081, (angle, x, y))


if __name__ == "__main__":
    unittest.main()
