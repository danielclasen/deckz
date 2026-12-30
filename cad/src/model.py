"""Named bodies for the serviceable base. No board mesh is printable."""

from dataclasses import dataclass
from functools import cached_property

from carrier import core
from gauges import samples
from housing import sole
from shapes import X, Z, cq, group, lay_back, rot
from shell import bezel, unibody
from signature import badge_parts, keeper, locks, roof

GRAPHITE = "#26323c"
SHALE = "#192129"
MINT = "#62edc4"


@dataclass
class Part:
    name: str
    world: cq.Shape
    build: cq.Shape
    colour: str = GRAPHITE


def lift(obj):
    return obj.translate((0, 0, -obj.BoundingBox().zmin))


def face_down(obj, p, trim=False):
    return rot(obj.translate((0, -p.toe, 0)), X, 180 - p.angle).translate(
        (0, 0, p.q if trim else p.landing)
    )


class Model:
    def __init__(self, p):
        self.p = p.verify()

    @cached_property
    def components(self):
        p = self.p
        shell = unibody(p)
        badge, mark = badge_parts(p)
        plate = sole(p)
        sled = core(p)
        key = keeper(p)
        parts = [
            Part("01_Monocoque", shell, face_down(shell, p)),
            Part("02_Badge", roof(p, badge), badge, "#111820"),
            Part("03_Chassis", plate, rot(lay_back(plate, p), Z, 180), SHALE),
            Part("04_Carrier", sled, lift(sled), "#42716b"),
            Part("02_Wordmark", roof(p, mark), mark, MINT),
            Part(
                "05_Keepers",
                roof(p, group(locks(p))),
                group(key.translate((sign * 7.5, 0, 0)) for sign in (-1, 1)),
                "#42716b",
            ),
        ]
        if not p.exposed:
            ring = bezel(p)
            parts.append(Part("06_Bezel", ring, face_down(ring, p, trim=True)))
        return parts

    @cached_property
    def checks(self):
        return [Part(name, b, b) for name, b in samples(self.p, self.components)]

    def kit(self):
        return self.components + self.checks


def colour(rgb):
    return cq.Color(*(int(rgb[i : i + 2], 16) / 255 for i in [1, 3, 5]))


def assembly(parts, name):
    a = cq.Assembly(name=name)
    for part in parts:
        a.add(part.world, name=part.name, color=colour(part.colour))
    return a
