"""Simplified, non-manufacturing clearance models. Never used in a print plate."""

from dataclasses import dataclass
from math import radians, sqrt, tan

from shapes import (
    Y,
    angled,
    back,
    box,
    cq,
    cut,
    cyl,
    fil,
    group,
    join,
    mirror,
    rot,
    rr,
    yz,
)


@dataclass
class Ref:
    name: str
    world: cq.Shape
    colour: str
    category: str


def device(p):
    """Dimensioned surrogate for review. The purchased Deck is never printed.
    The local XY plane follows the face. X is positive to the user's right.
    """
    top = p.q
    seat, y = p.landing, p.mid
    floor = seat - p.recess_floor
    # The case shoulders narrow slightly at the lip and then more quickly.
    # These three stations come from sections through the two reference cases.
    sections = []
    for depth, dx, bottom, upper in [
        (0, 0, 0, 0),
        (2.2, 0.09, 0.10, 0.10),
        (p.recess_floor, 1.08, 3.54, 1.78),
    ]:
        cross = rr(
            p.shell_width - 2 * dx,
            p.shell_height - bottom - upper,
            4.0,
            seat - depth,
            0.5,
            0,
            y + (bottom - upper) / 2,
        )
        sections.append(cq.Workplane(obj=cross).faces("<Z").val().outerWire())
    case = cq.Solid.makeLoft(sections, ruled=True)
    case = fil(case, "<Z", 1.20)
    # The two sloping lands straddle a recessed cable pocket. Close the top
    # corners with small radii. The central pad carries the threaded insert.
    hi = y + min(33.66, p.shell_height / 2 - 2)
    lo = y - 25.94
    near = p.body_allowance + (hi - lo) * tan(radians(p.shell_draft))
    flank = [(lo, floor + 0.35), (lo, near), (hi, p.body_allowance), (y + 38, floor + 0.35)]
    x1, x2 = -p.socket_x, p.shell_width / 2 - 3.08
    rails = [fil(yz(flank, a, b), "|X", 1.3) for a, b in [(x1, x2), (-x2, -x1)]]
    pad = rr(84.4, 29.3, 1.8, near, floor - near + 0.35, 0, y - 10.45)
    pad = fil(pad, "<Z", 0.7)
    body = join(case, *rails, pad)
    # The side-entry opening cuts into the left land in FRONT coordinates.
    port = rot(rr(3.45, 9.25, 1.32, p.socket_x - 3.5, 4.0, -p.socket_q, p.socket_s), Y, 90)
    boss = (0, y - 10.45, near)
    aperture = cyl(3.65, 7.8, (0, boss[1], near - 0.1))
    body = cut(body, port, aperture)
    insert = cut(cyl(3.63, 7.3, boss), cyl(2.12, 8, (0, boss[1], near - 0.2)))
    face = rr(p.deck_width, p.deck_height, 5.6, seat, p.lip_depth, 0, y)
    face = fil(face, ">Z", 0.95)
    face = fil(face, "<Z", 0.25)
    keys, glasses = [], []
    for row in (-1, 0, 1):
        for col in (-2, -1, 0, 1, 2):
            x = col * p.key_pitch + 0.044
            v = y + p.key_row + row * p.key_pitch
            keyh = p.deck_total - p.case_depth
            k = rr(16.5, 16.10, 1.42, top, keyh - 0.20, x, v)
            keys.append(fil(k, ">Z", min(0.59, 0.5 * keyh)))
            glasses.append(rr(14.68, 14.28, 1.36, top + keyh - 0.2, 0.20, x, v))

    def part(name, obj, col):
        return Ref("Ref_" + name, angled(obj, p), col, "device")

    return [
        part("Deck", body, "#191f25"),
        part("Insert", insert, "#c79c50"),
        part("Faceplate", face, "#22252b"),
        part("Keys", group(keys), "#12151c"),
        part("Glass", group(glasses), "#203d58"),
    ]


def electronics(p):
    a = p.header_span / 2
    z = p.pcb_z
    n = p.nose
    h = p.top
    pcb = rr(p.pcb_w, p.pcb_l, 0.6, z, p.pcb_t, 0, (p.tip + n) / 2)
    holes = [
        cyl(p.board_bore / 2, 5, (x, y + offset, z - 1))
        for offset in (0, p.hole_pitch)
        for x, y in p.holes
    ]
    pcb = cut(pcb, *holes)
    # Nominal black spacer + metal pin geometry. No added female sockets.
    first, last = p.pins
    hw = p.header_pitch / 2
    strips = group(
        [
            box(d * a - hw, d * a + hw, first - hw, last + hw, z - p.header_plastic, z)
            for d in (-1, 1)
        ]
    )
    pins = []
    for x in (-a, a):
        for i in range(p.header_n):
            y = first + i * p.header_pitch
            pins.append(
                box(x - 0.32, x + 0.32, y - 0.32, y + 0.32, z - p.pin_drop, z - p.header_plastic)
            )
    # A conservative radio and PoE volume, including underside fasteners.
    start = n - 15.7 - p.hat_length
    hat = rr(19.2, p.hat_length, 1.25, h + p.hat_height - 4.0, 1.6, 0, start + p.hat_length / 2)
    transformer = box(-8.6, 8.6, start + 0.7, n - 16.2, h, h + p.hat_height - 4.0)
    components = box(-7.3, 7.3, start + 1.5, n - 18.5, h + p.hat_height - 2.4, h + p.hat_height)
    nuts = group([cyl(2.15, 4, (x, y + p.hole_pitch, z - 4)) for x, y in p.holes])
    # Spacers and stock PoE fixings share a conservative keep-out at the end.
    nuts = cut(nuts, strips)
    radio = box(-6.3, 6.3, p.tip + 2, start - 0.7, h, h + 5.0)
    # Minimum clearance for chips and the underside card socket
    sd = box(-6.0, 6.0, p.tip + 3, p.tip + 19, z - 2.8, z)
    # A pair of side-actuated buttons, behind the panel and clear of the guide.
    switches = group(
        [box(-11.1, -7, n - 13, n - 9, z - 2.8, z), box(7, 11.1, n - 13, n - 9, z - 2.8, z)]
    )
    yj = n + p.projection_rj
    jack = box(-p.jack_width / 2, p.jack_width / 2, n - 15.25, yj, h, h + p.jack_height)
    hole = join(
        box(-6.13, 6.13, yj - 10, yj + 1, h + 1.7, h + 9.4),
        box(-3.25, 3.25, yj - 10, yj + 1, h + 8.9, h + 11.7),
    )
    jack = cut(jack, hole)
    gold = group(
        [
            box(u * 1.03 - 0.19, u * 1.03 + 0.19, yj - 9.6, yj - 1.6, h + 1.71, h + 2.10)
            for u in (-3.5, -2.5, -1.5, -0.5, 0.5, 1.5, 2.5, 3.5)
        ]
    )

    def socket(w, b, r, d):
        return back(rr(w, b, r, p.set_back - p.projection_usb - d, 6.1 + d, 0, p.usb_z), p)

    usb = cut(socket(9.1, 3.35, 1.55, 0), socket(8.35, 2.6, 1.26, 0.3))
    tongue = back(rr(6.6, 0.7, 0.25, p.set_back - p.projection_usb + 0.5, 4.9, 0, p.usb_z), p)

    def part(name, obj, col):
        return Ref("Ref_" + name, mirror(obj, p), col, "board")

    return [
        part("PCB", pcb, "#123734"),
        part("Spacers", strips, "#1b2022"),
        part("Pins", group(pins), "#dca160"),
        part("PoE_board", hat, "#182725"),
        part("PoE_keepout", transformer, "#30353a"),
        part("PoE_top", components, "#3b4341"),
        part("PoE_nuts", nuts, "#c0c6c6"),
        part("Radio", radio, "#34393b"),
        part("Card", sd, "#b1b8c5"),
        part("Switches", switches, "#dcd7c4"),
        part("RJ45", jack, "#b1bbc4"),
        part("Contacts", gold, "#eeb349"),
        part("USB", usb, "#b2bcc0"),
        part("Tongue", tongue, "#202526"),
    ]


def rounded_path(points, radius):
    """Polyline with a circular tangent fillet at every internal vertex.
    Adjacent bends can occupy different planes. Reject overlapping tangent runs.
    """
    edges = []
    start = points[0]
    for a, b, c in zip(points[:-2], points[1:-1], points[2:], strict=True):
        u = (b - a).normalized()
        v = (c - b).normalized()
        cos_half = sqrt((1 + u.dot(v)) / 2)
        run = radius * sqrt(1 - cos_half**2) / cos_half
        first = b - u * run
        mid = b + (v - u).normalized() * (radius / cos_half - radius)
        last = b + v * run
        assert (first - start).dot(u) >= -1e-5, "Tight cable bend. Check plug lengths and radius"
        if (first - start).Length > 1e-6:
            edges.append(cq.Edge.makeLine(start, first))
        edges.append(cq.Edge.makeThreePointArc(first, mid, last))
        start = last
    assert (points[-1] - start).dot(points[-1] - points[-2]) > -1e-5
    if (points[-1] - start).Length > 1e-6:
        edges.append(cq.Edge.makeLine(start, points[-1]))
    return cq.Wire.assembleEdges(edges)


def plug_bounds(p):
    start = p.socket_x + 0.36
    length = p.straight_len if p.straight_end else p.deck_elbow
    return start, start + length, p.socket_s - p.plug_width / 2, p.socket_s + p.plug_width / 2


def cable_path(p):
    """Both Deck plugs slide along -X. Only the angled one exits uphill.
    The return bends around the PoE stack and out through the rear panel.
    """
    V = cq.Vector
    x = p.lead_x * p.exit_side
    y = p.nose + p.projection_usb + p.elbow_out
    r = p.cable_radius
    uphill = V(0, p.c, p.s)
    into = V(0, p.s, -p.c)
    _, x1, _, s1 = plug_bounds(p)
    # The receptacle stays on one side of the recess even when the board
    # elbow reverses. A straight plug crossing back to that side needs a
    # higher arc over the PoE module before it can drop towards the return.
    crossing = p.straight_end and p.exit_side < 0
    if p.straight_end:
        start = V(p.face_point(x1, p.socket_s, p.socket_q))
        tangent = V(1, 0, 0)
        up = 0.75 if crossing else 0.44
        bend = uphill * up + into * sqrt(1 - up**2)
    else:
        start = V(p.face_point(x1 - 4.45, s1, p.socket_q))
        tangent = uphill
        bend = V(0.58 * p.exit_side, 0, 0) + into * sqrt(1 - 0.58**2)
    corner = start + tangent * r
    turn = corner + bend * (r + (18 if crossing else 12))
    lead = V(x, p.rear - 23, p.usb_z)
    board = V(p.exit_side * p.elbow_run, y, p.usb_z)
    path = rounded_path([start, corner, turn, lead, V(x, y, p.usb_z), board], r)
    return path, start, tangent


def route(p):
    path, start, direction = cable_path(p)
    cross = cq.Wire.makeCircle(p.lead_d / 2, start, direction)
    flex = cq.Solid.sweep(cross, [], path, True, False)
    assert flex.isValid()
    return flex, path.Length(), min(e.radius() for e in path.Edges() if e.geomType() == "CIRCLE")


def pigtail(p):
    z = p.usb_z
    low = p.nose + p.projection_usb
    plug = box(-5.8, p.elbow_run, low + 0.05, low + p.elbow_out + 3.9, z - 3.15, z + 3.15)
    plug = fil(fil(plug, "|Z", 2.2), ">Z or <Z", 0.85)
    x0, x1, s0, s1 = plug_bounds(p)
    q = p.socket_q
    elbow = box(x0, x1, s0, s1, q - p.plug_thickness / 2, q + p.plug_thickness / 2)
    elbow = fil(fil(elbow, "|X", 1.72), ">X or <X", 0.48)
    # Only the small portion of the metal collar outside the receptacle.
    collar = rot(rr(2.55, 8.15, 1.18, p.socket_x + 0.17, 0.19, -q, p.socket_s), Y, 90)
    wire, _, _ = route(p)

    def part(name, obj, colour="#242a31"):
        return Ref("Ref_" + name, obj, colour, "cable")

    return [
        part("Elbow", mirror(plug, p)),
        part("Flex", wire),
        part("Deck_end", angled(elbow, p)),
        part("Collar", angled(collar, p), "#c9b380"),
    ]


def references(p):
    return device(p) + electronics(p) + pigtail(p)
