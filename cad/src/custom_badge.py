"""Make a replacement roof badge from a readable label or closed DXF outlines.

Example: python src/custom_badge.py --label STUDIO --out my-badge
"""

import argparse
from pathlib import Path

from build import ROOT, mesh, step
from model import Part, assembly
from parameters import Design
from plates import write_plate
from shapes import cq, cut, group
from signature import blank


def outlines(label, font, dxf):
    if dxf:
        faces = cq.importers.importDXF(str(dxf)).faces().vals()
        if not faces or any(f.BoundingBox().zlen > 1e-5 for f in faces):
            raise ValueError("Use closed planar DXF outlines in the XY plane")
        return group(faces)
    if not label.strip() or len(label) > 60 or not label.isprintable():
        raise ValueError("Provide a short single-line label")
    if font and not font.is_file():
        raise FileNotFoundError(font)
    shape = (
        cq.Workplane("XY")
        .text(label, 10, 1, kind="bold", fontPath=str(font) if font else None, combine=False)
        .val()
    )
    faces = [f for f in shape.Faces() if f.BoundingBox().zmin > 0.9999]
    if not faces:
        raise ValueError("The chosen font did not produce visible glyphs")
    return group(faces)


def badge(p, front):
    # Centre the actual contours. Scale the face before extrusion so the
    # colour boundary stays at the same Z as the standard wordmark.
    box = front.BoundingBox()
    if box.zlen > 1e-5 or min(box.xlen, box.ylen) < 1e-5:
        raise ValueError("Place all artwork in one plane")
    scale = min((p.badge_w - 14) / box.xlen, (p.badge_h - 7.5) / box.ylen)
    centred = front.translate((-box.center.x, -box.center.y, -box.center.z)).scale(scale)
    volumes = [
        cq.Solid.extrudeLinear(f.outerWire(), f.innerWires(), (0, 0, p.artwork_t))
        for f in centred.Faces()
    ]
    mark = group(volumes).mirror("YZ")
    plain = blank(p)
    panel = cut(plain, mark)
    if not panel.isValid() or not mark.isValid() or len(panel.Solids()) != 1:
        raise ValueError("Check DXF contours, small islands or touching glyphs")
    if abs(panel.Volume() + mark.Volume() - plain.Volume()) > 0.002:
        raise ValueError("Overlapping artwork. Unite the outlines first")
    return panel, mark


def save(parts, out):
    out.mkdir(parents=True, exist_ok=True)
    elements = []
    for name, obj, colour in zip(("Badge", "Artwork"), parts, ("#151A20", "#F8F7ED"), strict=True):
        geom = mesh(obj, out / (name + ".stl"))
        elements.append(Part(name, obj, obj, colour))
    step(assembly(elements, "Custom"), out / "Custom.step")
    write_plate("Custom", out, out, [("Badge+Artwork", 128, 128)])
    w, h, t = geom.extents
    print(f"Artwork {w:.2f} x {h:.2f} x {t:.2f} mm")
    print("Inspect the face and fine strokes in the slicer before printing.")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    source = cli.add_mutually_exclusive_group(required=True)
    source.add_argument("--label", help="Short label, in reading order")
    source.add_argument("--dxf", type=Path, help="Readable, filled outline drawing")
    cli.add_argument("--font", type=Path, help="Optional local bold TTF for a text label")
    cli.add_argument("--params", type=Path, default=ROOT / "design.json")
    cli.add_argument("--out", type=Path, required=True, help="Separate output directory")
    args = cli.parse_args()
    save(badge(Design.load(args.params), outlines(args.label, args.font, args.dxf)), args.out)
