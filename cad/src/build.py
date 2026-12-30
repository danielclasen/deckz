"""Rebuild deckz with: python src/build.py --params design.json --out rebuilt"""

import argparse
import json
import re
from dataclasses import replace
from pathlib import Path

import trimesh

from carrier import core
from gauges import seat_ring
from hardware import fixings
from model import Model, assembly, face_down, lift
from parameters import Design
from plates import export_plates
from references import references, route
from shell import unibody

ROOT = Path(__file__).resolve().parents[1]


def mesh(shape, path):
    assert shape.isValid() and shape.Volume() > 0, path
    shape.exportStl(
        str(path), tolerance=0.014, angularTolerance=0.095, relative=False, parallel=False
    )
    m = trimesh.load(path, force="mesh")
    # A few triangles on the tangent side blends can have two identical
    # vertices after conversion to binary STL (float32). Omit zero-area
    # triangles only. Never fill gaps or alter any other faces to pass checks.
    good = m.area_faces > 0
    if not good.all():
        m.update_faces(good)
        m.remove_unreferenced_vertices()
        m.export(path)
        m = trimesh.load(path, force="mesh")
    assert m.is_volume and (m.area_faces > 0).all(), (
        path,
        m.is_watertight,
        m.is_winding_consistent,
    )
    return m


def step(obj, dest):
    if hasattr(obj, "exportStep"):
        obj.exportStep(str(dest))
    else:
        obj.export(str(dest), "STEP")
    # Drop workstation path strings from the optional STEP author field.
    raw = dest.read_text()
    raw = re.sub(r"FILE_NAME\([^\n]*?\.st(e)?p'", "FILE_NAME('" + dest.name + "'", raw)
    dest.write_text(raw)


def svg(ink, dest):
    """Readable 1:1 wordmark. CAD coordinates on the print plate reverse X."""
    contours = []
    for face in ink.mirror("YZ").Faces():
        if face.BoundingBox().zmax > 0.0001:
            continue
        for wire in face.Wires():
            pts = wire.sample(0.002)[0]
            contours.append("M" + " L".join(f"{p.x:.4f} {-p.y:.4f}" for p in pts) + " Z")
    assert len(contours) == len(ink.Solids()) + 1
    dest.write_text(
        '<svg xmlns="http://www.w3.org/2000/svg" width="48.05mm" height="7.8mm" '
        'viewBox="-24.025 -3.9 48.05 7.8">\n<title>deckz</title>\n'
        '<path fill-rule="evenodd" d="' + " ".join(contours) + '"/>\n</svg>\n'
    )


def build(p, out, scene=None, quick=False):
    m = Model(p)
    stls = out / "print" / "STL"
    steps = out / "step"
    custom = out / "custom"
    for d in [stls, steps / "parts", custom]:
        d.mkdir(parents=True, exist_ok=True)
    if scene:
        scene.mkdir(parents=True, exist_ok=True)
    p.save(out / "design.json")
    report = {}
    for part in m.kit():
        print("Part", part.name, flush=True)
        s = part.build
        obj = mesh(s, stls / (part.name + ".stl"))
        assert abs(obj.bounds[0, 2]) < 0.0001
        report[part.name] = {
            "mm": obj.extents.round(3).tolist(),
            "solids": len(s.Solids()),
            "cm3": round(s.Volume() / 1000, 3),
            "watertight": bool(obj.is_volume),
        }
        if not quick:
            if part.name.startswith(("T", "Custom")):
                folder = custom if part.name.startswith("Custom") else steps / "gauges"
                folder.mkdir(parents=True, exist_ok=True)
                step(part.build, folder / (part.name + ".step"))
            else:
                step(part.world, steps / "parts" / (part.name + ".step"))
    export_plates(p, out / "print")
    tile, ink = [replace(k, world=k.build) for k in m.components if k.name.startswith("02_")]
    svg(ink.build, custom / "deckz.svg")
    if not quick:
        step(assembly([tile, ink], "Badge"), custom / "Badge.step")
    tag = ("Edge" if p.exposed else "Frame") + ("" if p.grille_depth else "Flush")
    print("Assembly", tag, flush=True)
    parts = m.components
    refs = references(p) + fixings(p)
    if not quick:
        step(assembly(parts, "deckz_" + tag), steps / "deckz.step")
        step(assembly(parts + refs, "deckz_" + tag + "_study"), steps / "deckz-study.step")
    for straight in [False, True]:
        _, length, actual_r = route(replace(p, straight_end=straight))
        report["straight" if straight else "elbow"] = {
            "flex_mm": round(length, 3),
            "centreline_min_r_mm": round(actual_r, 3),
        }
    if scene:
        folder = scene / tag
        folder.mkdir(parents=True, exist_ok=True)
        data = {}
        for part in parts + refs:
            name = part.name
            path = folder / (name + ".stl")
            obj = mesh(part.world, path)
            data[name] = {
                "colour": part.colour,
                "category": getattr(part, "category", "shell"),
                "bbox": obj.bounds.round(3).tolist(),
            }
        (folder / "scene.json").write_text(json.dumps(data, indent=2))
    (out / "parts.json").write_text(json.dumps(report, indent=2) + "\n")


def tuning(p, out, quick=False):
    """Optional replacement shells with matching rings and a looser carrier."""
    for name, height in (("lighter", 0.22), ("firmer", 0.315)):
        q = replace(p, pad_proud=height).verify()
        print("Seat option", name, height, flush=True)
        dest = out / "tuning" / name
        dest.mkdir(exist_ok=True, parents=True)
        q.save(dest / "design.json")
        shell = unibody(q)
        front = face_down(shell, q)
        ring = seat_ring(q, front)
        for key, body in (("T1_Seat", ring), ("01_Monocoque", front)):
            mesh(body, dest / (key + ".stl"))
            if not quick:
                step(shell if key.startswith("01") else ring, dest / (key + ".step"))

    roomy = replace(p, pin_well=1.15).verify()
    dest = out / "tuning" / "wider-channels"
    dest.mkdir(exist_ok=True, parents=True)
    roomy.save(dest / "design.json")
    carrier = core(roomy)
    mesh(lift(carrier), dest / "04_Carrier.stl")
    if not quick:
        step(carrier, dest / "04_Carrier.step")


def cli():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--params", type=Path, default=ROOT / "design.json")
    parser.add_argument("--out", type=Path, default=ROOT / "rebuilt")
    parser.add_argument(
        "--scene", type=Path, help="Optional separate world-coordinate STL review data"
    )
    parser.add_argument(
        "--quick", action="store_true", help="Omit STEP files for quick visual checks"
    )
    parser.add_argument("--framed", action="store_true", help="Build the framed alternative")
    parser.add_argument("--flush", action="store_true", help="Flush side grilles")
    parser.add_argument("--all", action="store_true", help="All four face and grille combinations")
    parser.add_argument(
        "--tuning",
        action="store_true",
        help="Include 0.220 and 0.315 mm contacts and a 1.15 mm pin guide option",
    )
    a = parser.parse_args()
    p = Design.load(a.params)
    if a.all:
        if a.framed or a.flush or p.grille_depth <= 0:
            parser.error("--all needs a positive grille_depth and no individual variant flags")
        for exposed, recessed, name in [
            (True, True, "."),
            (False, True, "framed"),
            (True, False, "flush"),
            (False, False, "framed-flush"),
        ]:
            build(
                replace(p, exposed=exposed, grille_depth=p.grille_depth if recessed else 0),
                a.out / name,
                a.scene,
                a.quick,
            )
        if a.tuning:
            tuning(replace(p, exposed=True), a.out, a.quick)
    else:
        if a.flush:
            p = replace(p, grille_depth=0.0)
        if a.framed:
            p = replace(p, exposed=False)
        build(p, a.out, a.scene, a.quick)
        if a.tuning:
            tuning(p, a.out, a.quick)


if __name__ == "__main__":
    cli()
