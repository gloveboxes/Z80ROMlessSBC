import math
import runpy
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch


layout = runpy.run_path(str(Path(__file__).with_name("build-hp9556-speaker-kicad.py")))


class HP9556LayoutTest(unittest.TestCase):
    def test_model_only_preserves_board_and_schematic(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            board = root / "hp9556_speaker.kicad_pcb"
            schematic = root / "hp9556_speaker.kicad_sch"
            board.write_text("board in progress")
            schematic.write_text("schematic in progress")
            with patch.dict(layout["main"].__globals__, {"OUT": root}), \
                 patch.object(sys, "argv", ["generator", "--model-only"]):
                layout["main"]()
            self.assertEqual(board.read_text(), "board in progress")
            self.assertEqual(schematic.read_text(), "schematic in progress")
            self.assertTrue((root / "HP9556Speaker.3dshapes" / "assembly.wrl").is_file())

    def test_factory_copper_and_installed_jumpers_match_circuit(self):
        holes = layout["HOLES"]
        neighbors = {hole: set() for hole in holes}
        for a, b in [*layout["FACTORY"], *((a, b) for _, a, b, _ in layout["LINKS"])]:
            neighbors[a].add(b)
            neighbors[b].add(a)

        components = {}
        for hole in holes:
            if hole in components:
                continue
            pending = [hole]
            while pending:
                current = pending.pop()
                if current in components:
                    continue
                components[current] = hole
                pending.extend(neighbors[current])

        net_components = {}
        component_nets = {}
        for part in layout["PARTS"]:
            for hole, net in zip(part.holes, part.nets, strict=True):
                net = net or f"{part.ref}:{hole}"
                net_components.setdefault(net, set()).add(components[hole])
                component_nets.setdefault(components[hole], set()).add(net)
        self.assertTrue(all(len(groups) == 1 for groups in net_components.values()), net_components)
        self.assertTrue(all(len(nets) == 1 for nets in component_nets.values()), component_nets)

    def test_centered_socket_and_speaker_overhang(self):
        self.assertEqual(layout["SOCKET_CENTER"][0], 45 / 2)
        self.assertLess(layout["SOCKET_CENTER"][1], 20)
        self.assertGreater(layout["SPEAKER_CENTER"][1] + layout["SPEAKER_RADIUS"], 65)

    def test_supply_connections_and_straight_jumper(self):
        connector = next(part for part in layout["PARTS"] if part.ref == "J1")
        self.assertEqual(connector.holes, ("M3", "L3", "K5", "K3"))
        start, end = next((a, b) for name, a, b, _ in layout["LINKS"] if name == "W2")
        self.assertEqual((start, end), ("K2", "M2"))
        self.assertEqual(layout["HOLES"][start][1], layout["HOLES"][end][1])

    def test_pwm_jumper_ends_at_resistor_factory_pair(self):
        links = {name: (a, b, net) for name, a, b, net in layout["LINKS"]}
        self.assertEqual(links["W0"], ("K4", "N5", "PWM"))
        self.assertNotIn("B1", links)
        r2 = next(part for part in layout["PARTS"] if part.ref == "R2")
        self.assertEqual(r2.holes, ("O5", "N7"))
        self.assertIn(("N5", "O5"), layout["FACTORY"])

    def test_base_net_uses_one_wire_and_no_shared_wire_hole(self):
        links = {name: (a, b, net) for name, a, b, net in layout["LINKS"]}
        self.assertEqual(links["W3"], ("O7", "O9", "BASE"))
        self.assertNotIn("W4", links)
        r3 = next(part for part in layout["PARTS"] if part.ref == "R3")
        self.assertEqual(r3.holes, ("N7", "L8"))
        for pair in (("N7", "O7"), ("N9", "O9")):
            self.assertIn(pair, layout["FACTORY"])

        leads = {}
        for part in layout["PARTS"]:
            for hole in part.holes:
                leads.setdefault(hole, []).append(part.ref)
        self.assertEqual({hole: refs for hole, refs in leads.items() if len(refs) > 1},
                         {"N7": ["R2", "R3"]})
        wire_holes = [hole for _, a, b, _ in layout["LINKS"] for hole in (a, b)]
        self.assertEqual(len(wire_holes), len(set(wire_holes)) + 2)  # N11 joins W6 and B2; O15 joins B3 and B4
        self.assertFalse(set(wire_holes) & set(leads))

    def test_simplified_jumper_paths_and_factory_pairs(self):
        links = {name: (a, b, net) for name, a, b, net in layout["LINKS"]}
        self.assertEqual(links["W5a"], ("G10", "J10", "TRIM_IN"))
        self.assertIn(("F10", "G10"), layout["FACTORY"])
        self.assertEqual(links["W5b"], ("K10", "N12", "TRIM_IN"))
        self.assertEqual(links["W5c"], ("O12", "O13", "TRIM_IN"))
        self.assertEqual(links["W6"], ("O10", "N11", "COLLECTOR"))
        self.assertEqual(links["B2"], ("N11", "K11", "COLLECTOR"))
        for pair in (("J10", "K10"), ("N12", "O12")):
            self.assertIn(pair, layout["FACTORY"])

        w5b = layout["jumper_path"]("W5b", "K10", "N12")
        b2 = layout["jumper_path"]("B2", "N11", "K11")
        # W5b crosses B2 halfway along W5b; wire radii are 0.35 mm.
        crossing_x = (w5b[1][0] + w5b[2][0]) / 2
        self.assertAlmostEqual((w5b[1][1] + w5b[2][1]) / 2, b2[1][1])
        self.assertLess(b2[2][0], crossing_x)
        self.assertLess(crossing_x, b2[1][0])
        self.assertGreater(w5b[1][2] - b2[1][2], 0.7)
        self.assertLess(layout["jumper_path"]("W5c", "O12", "O13")[1][2] + 0.35, 5)

    def test_top_jumper_ends_clear_component_bodies(self):
        holes = layout["HOLES"]
        envelopes = {}
        for part in layout["PARTS"]:
            anchor = layout["SPEAKER_CENTER"] if part.ref == "LS1" else holes[part.holes[0]]
            _, _, envelope = layout["body"](part, anchor)
            if envelope:
                envelopes[part.ref] = envelope
        for name, a, b, _ in layout["LINKS"]:
            for hole in (a, b):
                x, y = holes[hole]
                for ref, ((cx, cy), (width, height)) in envelopes.items():
                    if ref == "RV1" and hole in {"O13", "N14", "O15"}:
                        continue
                    with self.subTest(link=name, hole=hole, component=ref):
                        self.assertFalse(abs(x - cx) <= width / 2 and abs(y - cy) <= height / 2)

    def test_component_envelopes_do_not_overlap(self):
        holes = layout["HOLES"]
        envelopes = []
        for part in layout["PARTS"]:
            anchor = layout["SPEAKER_CENTER"] if part.ref == "LS1" else holes[part.holes[0]]
            _, _, envelope = layout["body"](part, anchor)
            if envelope:
                envelopes.append((part.ref, *envelope))
        for i, (ref, (x, y), (width, height)) in enumerate(envelopes):
            for other, (ox, oy), (owidth, oheight) in envelopes[i + 1:]:
                with self.subTest(first=ref, second=other):
                    self.assertTrue(abs(x - ox) > (width + owidth) / 2
                                    or abs(y - oy) > (height + oheight) / 2)

    def test_speaker_envelope_clears_components_and_jumper_ends(self):
        cx, cy = layout["SPEAKER_CENTER"]
        radius = layout["SPEAKER_RADIUS"]
        holes = layout["HOLES"]
        for part in layout["PARTS"]:
            if part.ref == "LS1":
                continue
            _, _, envelope = layout["body"](part, holes[part.holes[0]])
            if envelope:
                (x, y), (width, height) = envelope
                distance = math.hypot(max(abs(x - cx) - width / 2, 0),
                                      max(abs(y - cy) - height / 2, 0))
                with self.subTest(component=part.ref):
                    self.assertGreater(distance, radius)
        for name, a, b, _ in layout["LINKS"]:
            for hole in (a, b):
                x, y = holes[hole]
                with self.subTest(link=name, hole=hole):
                    self.assertGreater(math.hypot(x - cx, y - cy), radius)


if __name__ == "__main__":
    unittest.main()
