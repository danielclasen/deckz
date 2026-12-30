"""Check for unsupported islands and measure previous-layer reach.

This is a geometry check, not a bead or material simulation. The same parts
also need to pass a slicer check in the intended print orientation.
"""

import argparse
from pathlib import Path

import numpy as np
import shapely as sg
import trimesh

from _project import ROOT
from verify import require


def layers(m, first=0.30, height=0.18):
    """Horizontal mid-layer contours. Stitch shared edges in floating point
    before computing filled regions. Keep disconnected rings and holes."""
    tri = m.triangles
    low = tri[:, :, 2].min(1)
    high = tri[:, :, 2].max(1)
    maxz = high.max()
    h = list(np.arange(first + 0.5 * height, maxz, height))
    for z in [first / 2, *h]:
        cut = z + 0.0000013
        idx = np.flatnonzero((low < cut) & (high > cut))
        t = tri[idx]
        start = t.reshape(-1, 3)
        end = t[:, [1, 2, 0]].reshape(-1, 3)
        cross = (start[:, 2] < cut) != (end[:, 2] < cut)
        a = start[cross]
        b = end[cross]
        points = a[:, :2] + ((cut - a[:, 2]) / (b[:, 2] - a[:, 2]))[:, None] * (b[:, :2] - a[:, :2])
        lines = points.round(6).reshape(-1, 2, 2)
        poly = sg.build_area(sg.multilinestrings(lines))
        if not poly.is_valid:
            poly = sg.make_valid(poly)
        yield round(float(z + (0.5 * height if z > first else 0.5 * first)), 5), poly


def survey(name, m, first, height):
    old = None
    raw = []
    floats = []
    total = 0
    for z, pg in layers(m, first, height):
        total += 1
        require(not pg.is_empty, f"{name} missing layer at {z}")
        if old is not None:
            for solid in sg.get_parts(pg):
                if solid.area > 1e-5 and (
                    not old.intersects(solid) or solid.intersection(old).area < 1e-5
                ):
                    floats.append([z, round(solid.area, 4), np.round(solid.bounds, 3).tolist()])
            diff = pg.difference(old.buffer(0.24, quad_segs=5))
            if diff.area > 0.00001:
                pts = sg.get_coordinates(sg.segmentize(diff, 0.18))
                a = sg.distance(sg.points(pts), old)
                k = np.argmax(a)
                raw.append(
                    [round(float(a[k]), 3), z, round(diff.area, 2), np.round(pts[k], 3).tolist()]
                )
        old = pg
    require(not floats, f"{name} unsupported contours {floats[:3]}")
    # Straight, small bridges are intentional. Guard against reintroducing a
    # large shelf, tall unsupported curl, or a suspended first layer at a notch.
    worst = max(raw, default=[0.24, 0, 0, None])
    require(worst[0] <= 1.55, f"{name} reach above 1.55 mm, layer detail {worst}")
    limit = f"{worst[0]:.3f}" if raw else "<=0.240"
    print(f"{name:16} {total:3d} layers. No floating regions. Max sampled reach {limit} mm")


def check(root, first, height):
    folder = root / "print" / "STL"
    print(root.name)
    # The two materials combined have the envelope of
    # Custom_Blank. tests/verify.py checks registration and volumes.
    for f in sorted(folder.glob("*.stl")):
        if f.stem.startswith("02_"):
            continue
        survey(f.stem, trimesh.load(f, force="mesh"), first, height)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("folder", nargs="?", type=Path, default=ROOT)
    cli.add_argument("--all", action="store_true")
    cli.add_argument("--first", type=float, default=0.30)
    cli.add_argument("--height", type=float, default=0.18)
    args = cli.parse_args()
    require(0 < args.first < 1 and 0 < args.height < 1, "Layer heights in mm")
    check(args.folder, args.first, args.height)
    if args.all:
        for name in ("framed", "flush", "framed-flush"):
            check(args.folder / name, args.first, args.height)
        for f in sorted((args.folder / "tuning").glob("*/*.stl")):
            survey(
                f.parent.name + "/" + f.stem, trimesh.load(f, force="mesh"), args.first, args.height
            )
