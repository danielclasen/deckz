"""Indicative screw head and shank envelopes, shown separately from printed parts."""

from references import Ref
from shapes import X, cq, cut, cyl, group, join, mirror, rot


def hex_drive(r, depth, top):
    return (
        cq.Workplane("XY")
        .workplane(offset=top - depth)
        .polygon(6, 2 * r)
        .extrude(depth + 0.1)
        .val()
    )


def screw(flat=False):
    if flat:
        a = cyl(1.50, 10.15, (0, 0, -12))
        b = cq.Solid.makeCone(1.50, 3.35, 1.85, (0, 0, -1.85))
        return cut(join(a, b), hex_drive(1.16, 0.96, 0))
    r, R, h = 1.5, 2.8, 2.25
    a = join(cyl(r, 8, (0, 0, -8)), cyl(R, h, (0, 0, 0)))
    a = cq.Workplane(obj=a).edges(">Z").fillet(0.52).val()
    return cut(a, hex_drive(r * 0.85, h * 0.58, h))


def fixings(p):
    f = rot(screw(True), X, 180)
    m = screw()
    under = group([f.translate((x, y, p.hatch_z + 0.35)) for x, y in p.sole_fix])
    carrier = group([m.translate((x, y, p.carrier_z + p.carrier_thickness)) for x, y in p.base_fix])

    def item(name, obj):
        return Ref("Ref_" + name, mirror(obj, p), "#454b50", "fixings")

    return [item("Sole_M3", under), item("Foot_M3", carrier)]
