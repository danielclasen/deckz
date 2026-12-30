"""Verify the exported geometry. Run with regular Python, without -O."""

import argparse
import json
from dataclasses import replace
from math import atan2, degrees, pi
from pathlib import Path

import trimesh

from _project import ROOT
from hardware import fixings
from housing import sole
from parameters import Design
from references import device, electronics, pigtail, route
from shapes import box, cq, group
from shell import unibody
from signature import blank, locks, roof


def require(ok, why):
    if not ok:
        raise ValueError(why)


def common(a, b):
    return sum(s.Volume() for s in a.intersect(b).Solids())


def clear(a, b, label):
    v = common(a, b)
    require(v < 1.0e-4, f"{label} common volume {v} mm3")


def angled_line(e):
    v = e.tangentAt()
    return round(degrees(atan2(v.z, v.y)) % 180, 5) % 180


def directions(s, p):
    """Measure the exported faces and the line segments on BOTH side walls."""
    banks = []
    slope_faces = set()
    face_planes = []
    for f in s.Faces():
        if f.geomType() != "PLANE":
            continue
        x, y, z = f.normalAt().toTuple()
        if abs(x) > 0.99999 and len(f.innerWires()) == 8:
            banks.append(f)
        if abs(x) < 0.00001 and abs(y * z) > 0.1 and f.Area() > 200:
            angle = degrees(atan2(-y, z)) % 180
            if abs(angle - p.angle) < 0.0001:
                face_planes.append(f)
            elif abs(angle - p.angle - 90) < 0.0001:
                slope_faces.add(1 if z > 0 else -1)
            elif abs(angle - 45) > 0.0001:
                raise ValueError(f"Unexpected shell angle {angle}")
    require(
        len(face_planes) > 0 and slope_faces == {1, -1}, "Check face, roof and underside angles"
    )
    require(len(banks) == 2, "Expected an eight-slot grille on each cheek")
    for f in banks:
        require(abs(abs(f.Center().x) - (p.half - p.grille_depth)) < 0.001, "Grille depth")
        turns = sorted(angled_line(e) for e in f.outerWire().Edges() if e.geomType() == "LINE")
        expect = sorted(round(d, 5) for d in [0, p.angle, 90, p.angle + 90, p.angle + 90])
        if not p.grille_depth:
            expect = sorted([*expect, 45.0])  # exposed chamfer on the plain cheek
        require(turns == expect, f"Grille frame {turns} expected {expect}")
        for w in f.innerWires():
            lines = [e for e in w.Edges() if e.geomType() == "LINE"]
            require(
                len(lines) == 2 and all(abs(angled_line(i) - p.angle - 90) < 0.0001 for i in lines),
                "The vent axes must be perpendicular to the face",
            )
    print(
        f"  face {p.angle:.2f}°, roof and underside {90 - p.angle:.2f}°, 16 aligned slots, recess {p.grille_depth:.2f} mm"
    )


def step(path):
    part = cq.importers.importStep(str(path)).val()
    require(bool(part.Solids()) and part.isValid(), f"Invalid STEP {path.name}")
    return part


def exports(path):
    p = Design.load(path / "design.json")
    print("Checking", path.name)
    report = json.loads((path / "parts.json").read_text())
    names = [
        "01_Monocoque",
        "02_Badge",
        "02_Wordmark",
        "03_Chassis",
        "04_Carrier",
        "05_Keepers",
        "T1_Seat",
        "T2_Receiver",
        "T3_Ports",
        "T4_Pilots",
        "Custom_Blank",
    ]
    if not p.exposed:
        names.append("06_Bezel")
    require(set(report) == set(names) | {"straight", "elbow"}, "Manifest contents")
    for name in names:
        f = path / "print" / "STL" / (name + ".stl")
        obj = trimesh.load(f, force="mesh")
        require(obj.is_volume and obj.volume > 0, name + " is not a closed volume")
        require(abs(obj.volume / 1000 - report[name]["cm3"]) < 0.05, name + " mesh volume")
        require(abs(obj.bounds[0, 2]) < 1.0e-4, name + " plate contact")
        want = {"02_Wordmark": 8, "05_Keepers": 2}.get(name, 1)
        require(
            report[name]["solids"] == want and obj.body_count == want, name + " unexpected pieces"
        )
    solids = [step(s) for s in sorted((path / "step" / "parts").glob("*.step"))]
    require(len(solids) == (6 if p.exposed else 7), "Wrong number of CAD parts")
    shell, tile, mark, plate, sled, keepers, *rim = solids
    clear(shell, keepers, "Roof vs keeper")
    clear(tile, keepers, "Badge vs keeper")
    if rim:
        clear(shell, rim[0], "Trim registration")
        for dist in (0.25, 1.5, 4):
            clear(shell, rim[0].translate((0, -p.s * dist, p.c * dist)), "Trim insertion")
    gauges = [step(s) for s in sorted((path / "step" / "gauges").glob("*.step"))]
    require(len(gauges) == 4, "Expected four check parts")
    plain = step(path / "custom" / "Custom_Blank.step")
    two = step(path / "custom" / "Badge.step")
    require(abs(two.Volume() - plain.Volume()) < 0.005, "Co-print vs plain volume")
    require(abs(tile.Volume() + mark.Volume() - plain.Volume()) < 0.005, "Artwork volume")
    clear(tile, mark, "Matched colour")
    clear(shell, tile, "Badge lugs vs shell")
    directions(shell, p)
    clean = step(path / "step" / "deckz.step")
    # Use the same integration precision for the nested assembly and the
    # stand-alone shapes, then compare every body including both keepers.
    members = [b for s in solids for b in s.Solids()]

    def signature(body):
        return (round(body.Volume(1e-6), 3), *(round(v, 3) for v in body.Center().toTuple()))

    require(
        sorted(map(signature, members)) == sorted(map(signature, clean.Solids())),
        "Assembly membership",
    )
    require(
        abs(sum(s.Volume(1e-6) for s in solids) - clean.Volume(1e-6)) < 0.05, "Assembly contents"
    )
    study = step(path / "step" / "deckz-study.step")
    require(len(study.Solids()) > len(clean.Solids()) + 20, "Study reference bodies missing")
    clear(plate, sled, "carrier vs tray")
    clear(shell, plate, "shell vs tray")
    clear(shell, mark, "inlay vs shell")
    print(
        f"  {len(names)} closed STL files, {len(solids) + 8} valid STEP files, seated tray and registered inlay"
    )
    return p, plate, sled


def options(root):
    p = Design.load(root / "design.json")
    for option, height in (("lighter", 0.220), ("firmer", 0.315)):
        out = root / "tuning" / option
        require(
            Design.load(out / "design.json") == replace(p, pad_proud=height),
            option + " unexpected changes",
        )
        for stem in ("01_Monocoque", "T1_Seat"):
            solid = step(out / (stem + ".step"))
            obj = trimesh.load(out / (stem + ".stl"), force="mesh")
            require(
                obj.is_volume and obj.body_count == 1 and abs(obj.volume - solid.Volume()) < 50,
                option + " mesh",
            )
            require(abs(obj.bounds[0, 2]) < 0.0001, option + " print orientation")
        print(" ", option, "replacement shell and seat sample")

    roomy = root / "tuning" / "wider-channels"
    require(
        Design.load(roomy / "design.json") == replace(p, pin_well=1.15),
        "Alternate channel dimensions",
    )
    carrier = step(roomy / "04_Carrier.step")
    obj = trimesh.load(roomy / "04_Carrier.stl", force="mesh")
    require(
        obj.is_volume and obj.body_count == 1 and abs(obj.volume - carrier.Volume()) < 25,
        "wider carrier",
    )
    clear(carrier, group(x.world for x in electronics(p)), "Wider carrier electronics")


def interface(p, plate, sled):
    print("Checking the flat carrier and return opening")
    pcb = group(x.world for x in electronics(p))
    deck = device(p)[0].world
    clear(deck, pcb, "Deck rear vs electronics")
    clear(sled, pcb, "Carrier vs electronics")
    hw = [q.world for q in fixings(p)]
    all_screws = group(hw)
    clear(all_screws, pcb, "Screws vs electronics")
    under, foot = hw
    for offset in (-p.slot_adjust, 0, p.slot_adjust):
        along = group([pcb, sled]).translate((0, offset, 0))
        clear(plate, along, f"Carrier travel {offset:+.2f}")
    # Only the specified threads can overlap their own undersized pilots.
    pilot_interference(foot, plate, 4, 1.5, p.pilot3 / 2, 8 - p.carrier_thickness)
    clear(under, plate, "Countersinks")
    clear(foot, sled, "Slot clearance")
    board_assembly = group([plate, sled, pcb, foot])
    for exposed in (True, False):
        shell = unibody(replace(p, exposed=exposed), loaded=True)
        if exposed:
            edge = shell
        clear(shell, deck, "Seated Deck housing")
        pilot_interference(under, shell, 4, 1.5, p.pilot3 / 2, p.hatch_z + 0.35 + 12 - p.carrier_z)
        # Install with the four outer screws removed, rising from below.
        for dz in (-32, -25, -18, -12, -6, -3, -1, 0):
            clear(shell, board_assembly.translate((0, 0, dz)), f"Tray insertion {dz} mm")
        print(
            "  exposed" if exposed else "  framed", "seat, tray travel and pilot interference pass"
        )
    q = replace(p, exposed=True)
    shell = group([edge, roof(q, blank(q)), roof(q, group(locks(q)))])
    for side in (-1, 1):
        q = replace(p, exit_side=side)
        pan = sole(q)
        x = side * q.return_x
        z = q.usb_z + 1.5
        # A rectangular gauge passed lengthways through the cable aperture.
        clear(
            pan,
            box(x - 7.7, x + 7.7, p.seam - 8, p.rear + 4, z - 3.15, z + 3.15),
            "15.4 × 6.3 plug gauge",
        )
        for straight in (False, True):
            v = replace(q, straight_end=straight)
            lead = pigtail(v)
            flex, length, r = route(v)
            require(abs(v.cable_radius - r) < 0.001, "Cable arc")
            clear(lead[0].world, pan, "Board plug vs tray")
            clear(lead[0].world, pcb, "Board plug vs PCB")
            clear(lead[2].world, deck, "Deck plug vs recess")
            gaps = [flex.distance(s) for s in (pcb, pan, sled, shell, deck, all_screws)]
            require(min(gaps) > 0.1, "Cable clearance " + str(gaps))
            print(
                f"  exit {side:+d} {'straight' if straight else 'elbow'}  flex {length:.2f} mm  min R{r:.2f}  shell {gaps[3]:.2f}  board {gaps[0]:.2f} mm"
            )


def pilot_interference(screws, body, n, r, drill, depth):
    actual = common(screws, body)
    theory = pi * (r * r - drill * drill) * depth * n
    require(abs(theory - actual) < 0.002, f"Pilot overlap {actual:.5f} mm3 expected {theory:.5f}")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("folder", nargs="?", type=Path, default=ROOT)
    ap.add_argument("--all", action="store_true", help="Verify all four folders")
    ap.add_argument(
        "--mechanics",
        action="store_true",
        help="Test nominal mechanical interfaces, both cable routes and both elbow sides",
    )
    args = ap.parse_args()
    base = exports(args.folder)
    if args.all:
        for folder in ("framed", "flush", "framed-flush"):
            exports(args.folder / folder)
    if (args.folder / "tuning").exists():
        options(args.folder)
    if args.mechanics:
        interface(*base)
    print("PASS")
