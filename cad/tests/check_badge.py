"""Badge feature check at a 0.62 mm line width plus a custom DXF exercise."""

import tempfile
from pathlib import Path

import ezdxf
from shapely import Polygon

from _project import ROOT
from custom_badge import badge, outlines
from parameters import Design
from signature import artwork, blank
from verify import clear, require


def footprint(wire):
    return [v.toTuple()[:2] for v in wire.sample(0.002)[0]]


def feature_check(p):
    sections = []
    for f in artwork(p).Faces():
        if f.BoundingBox().zmax > 0.0001:
            continue
        region = Polygon(footprint(f.outerWire()), holes=[footprint(w) for w in f.innerWires()])
        sections.append(region)
        # Eroding each side by one road leaves a connected centre and retains
        # the counter in D. This is a geometric screen, not an extrusion test.
        inside = region.buffer(-0.62)
        require(
            not inside.is_empty
            and inside.geom_type == "Polygon"
            and len(inside.interiors) == len(region.interiors),
            "Stroke or counter pinched",
        )
    require(len(sections) == 8, "Logo faces")
    gap = min(a.distance(b) for i, a in enumerate(sections) for b in sections[i + 1 :])
    require(gap > 1.10, "Artwork gap")
    print(f"Eight continuous regions after 0.62 mm inset. Closest gap {gap:.3f} mm")


def dxf_check(p):
    with tempfile.TemporaryDirectory() as d:
        path = Path(d) / "badge.dxf"
        drawing = ezdxf.new("R2010")
        m = drawing.modelspace()
        m.add_circle((0, 0), 4)
        m.add_circle((0, 0), 2)
        m.add_lwpolyline([(6, 4), (12, 4), (12, 1), (6, 1)], close=True)
        m.add_lwpolyline([(6, -4), (12, -4), (12, -1), (6, -1)], close=True)
        drawing.saveas(path)
        panel, mark = badge(p, outlines(None, None, path))
    clear(panel, mark, "Matched DXF")
    require(len(mark.Solids()) == 3, "All DXF shapes must be present")
    require(abs(mark.Volume() + panel.Volume() - blank(p).Volume()) < 0.005, "Blank volume")
    require(abs(mark.BoundingBox().zlen - p.artwork_t) < 0.001, "Graphic depth")
    require(mark.Center().x < 0, "Mirror once for face-down printing")
    print("Custom DXF includes an internal hole and two independent rectangles")


if __name__ == "__main__":
    p = Design.load(ROOT / "design.json")
    # The stock badge ends the accent colour on the fourth layer of the reference print.
    reference_depth = 0.30 + 3 * 0.18
    require(abs(Design().artwork_t - reference_depth) < 1e-6, "Default badge depth")
    require(abs(p.artwork_t - reference_depth) < 1e-6, "Stock JSON badge depth")
    require(abs(artwork(p).BoundingBox().zlen - reference_depth) < 1e-6, "Four-layer logo")
    feature_check(p)
    dxf_check(p)
    print("PASS")
