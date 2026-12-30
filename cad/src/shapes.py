"""Small OpenCascade helpers. Positions and angles are in mm and degrees."""

from math import hypot

import cadquery as cq
from cadquery.selectors import NearestToPointSelector as At

X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)
ORIGIN = (0, 0, 0)


def box(x0, x1, y0, y1, z0, z1):
    return cq.Solid.makeBox(x1 - x0, y1 - y0, z1 - z0, (x0, y0, z0))


def cyl(r, h, pt, axis=Z):
    return cq.Solid.makeCylinder(r, h, pt, axis)


def cut(obj, *tools):
    return obj.cut(*tools).clean()


def join(obj, *more):
    return obj.fuse(*more).clean()


def group(parts):
    return cq.Compound.makeCompound(list(parts))


def edges(obj, sel):
    return cq.Workplane(obj=obj).edges(sel)


def fil(obj, sel, r):
    return edges(obj, sel).fillet(r).val()


def bev(obj, sel, r):
    return edges(obj, sel).chamfer(r).val()


def rr(w, h, r, z, t, x=0, y=0):
    """Rounded rectangle with 2D radius r in XY, rising from z by t."""
    b = box(x - w / 2, x + w / 2, y - h / 2, y + h / 2, z, z + t)
    return fil(b, "|Z", r) if r else b


def poly(coords, low, high, plane="XY"):
    return (
        cq.Workplane(plane).workplane(offset=low).polyline(coords).close().extrude(high - low).val()
    )


def yz(coords, x0, x1):
    return poly(coords, x0, x1, "YZ")


def rot(obj, axis, theta):
    return obj.rotate(ORIGIN, axis, theta)


def angled(obj, p):
    return rot(obj, X, p.angle).translate((0, p.toe, 0))


def back(obj, p):
    """Local coordinates on the rear are X, Z, depth forward into the cowl."""
    return rot(obj, X, 90).translate((0, p.rear, 0))


def lay_back(obj, p):
    return rot(obj.translate((0, -p.rear, 0)), X, -90)


def mirror(obj, p):
    return obj if p.exit_side == 1 else obj.mirror("YZ")


def counter(x, y, thick):
    # 90 degree countersink, including 0.35 mm allowance to bury the screw head
    stem = cyl(1.75, thick + 2, (x, y, -1))
    cone = cq.Solid.makeCone(1.75, 3.55, 1.8, (x, y, thick - 2.15))
    rim = cyl(3.55, 1.35, (x, y, thick - 0.35))
    return join(stem, cone, rim)


def slot(x, y, z0, z1, width, travel):
    return (
        cq.Workplane("XY")
        .workplane(offset=z0)
        .center(x, y)
        .slot2D(width + 2 * travel, width, 90)
        .extrude(z1 - z0)
        .val()
    )


def capsule(a, b, r, z, h):
    ax, ay = a
    bx, by = b
    length = hypot(bx - ax, by - ay)
    u = -(by - ay) * r / length
    v = (bx - ax) * r / length
    mid = poly([(ax + u, ay + v), (bx + u, by + v), (bx - u, by - v), (ax - u, ay - v)], z, z + h)
    return join(mid, cyl(r, h, (ax, ay, z)), cyl(r, h, (bx, by, z)))


def round_heel(p, obj):
    """Same sole return on both pieces. Printed from the rear on the tray.
    Keep the gentle tangent into the sole, with a 45 degree run up to it.
    Only the first 0.14 mm of the bed-side roll exceed 45 degrees.
    """
    z, y = p.underside, p.rear
    # Keep a continuous bed contact strip under the return opening.
    # This leaves 1.90 mm below the opening before the small edge break.
    sill = p.usb_z + 1.5 - p.return_h / 2
    bevel = min(p.heel_round * 0.5858, sill - z - 1.90)
    assert bevel > 0.30 * p.heel_round, "Move the return opening away from the sole"
    obj = bev(obj, At((0, y, z)), bevel)
    obj = fil(obj, At((0, y - bevel, z)), p.heel_round)
    return fil(obj, At((0, y, z + bevel)), 0.46)
