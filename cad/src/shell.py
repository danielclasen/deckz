"""Continuous face-down shell. Its underside is open for the removable sole."""

from cadquery.selectors import NearestToPointSelector as At

from shapes import angled, back, box, cq, cut, cyl, fil, join, round_heel, rr, yz


def blend(obj, point, r):
    return fil(obj, At(point), r)


def wedge(p, inside=False):
    """Both exposed returns follow the same slope, with a tangent foot.
    Solve their positions from the actual contact points at the fascia.
    """
    t = p.wall if inside else 0
    half = p.half - t
    bottom = p.underside if not inside else 14.5
    rear = p.rear - t
    lo = p.low_edge + t if inside else p.lo
    hi = p.hi - (p.roof_t if inside else 0)
    # In deck coordinates the upper and lower surfaces are constant S.
    # This holds the full contact width and gives an exact square corner.
    q = p.landing - p.face_skin if inside else p.rim_q
    nose = p.toe + (lo - p.s * bottom) / p.c
    upper = (hi - p.c * (rear - p.toe)) / p.s
    a, b = [p.face_point(0, h, q)[1:] for h in (lo, hi)]
    profile = [a, b, (rear, upper), (rear, bottom), (nose, bottom)]
    w = yz(profile, -half, half)
    w = blend(w, (0, rear, upper), p.crown - t)
    if not inside:
        w = blend(w, (0, nose, bottom), (p.toe_round if p.exposed else 19.0))
        w = round_heel(p, w)
    else:
        w = blend(w, (0, nose, bottom), 3.0 if p.exposed else 6.8)
        w = blend(w, (0, rear, bottom), 1.6)
    # This sweep ties the side cheek to the entire roof and lower return.
    for sign in (-1, 1):
        m = p.face_point(half * sign, hi, q - 12)
        w = blend(w, m, (5.8 if p.exposed else p.roll) - t)
    if not inside:
        # Rounded in plan, short eased border on the print face
        pt = p.face_point(0, p.hi, p.rim_q)
        w = blend(w, pt, 0.32)
    return w


def shoulder_run(p):
    # The short release ramp reaches the pocket at this depth. Starting
    # the shell taper earlier can leave a disconnected strip over the slot.
    return max(p.face_skin, 5.40 + p.spring_web + p.spring_gap + 0.18)


SIDE_DRAFT = 0.179


def socket_sections(p):
    """X half-width, lower S, upper S, radius at depth D from the lip.
    The case narrows in all three views. Follow the sides at about 10 degrees,
    the top at 17 degrees and the faster bottom return on a printable ramp.
    Continue into the hollow shell so the cut never ends in a flat shelf.
    """
    x = p.seat_width / 2
    low = p.mid - p.seat_height / 2
    high = p.mid + p.seat_height / 2
    start = shoulder_run(p)
    # The underside needs the steepest relief. It still advances less than
    # one layer thickness laterally on each new course.
    for d in (-1.0, start, 33.0):
        k = max(0, d - start)
        yield d, x - SIDE_DRAFT * k, low + 0.97 * k, high - 0.305 * k, 3.55 if p.exposed else 2.85


def socket(p):
    wires = []
    for d, x, low, high, r in socket_sections(p):
        ring = rr(x * 2, high - low, r, p.landing - d, 0.5, 0, (low + high) / 2)
        wires.append(cq.Workplane(obj=ring).faces("<Z").val().outerWire())
    return angled(cq.Solid.makeLoft(wires, ruled=True), p)


def registers(p, sockets=False):
    """Four dowels on the optional surround, under the side rails.
    Its landing plane coincides with Z=0 of the shell. These never touch the Deck.
    """
    x = p.open_w / 2 + p.rail / 2
    parts = []
    for sign in (-1, 1):
        for y in (p.mid - 27.0, p.mid + 27.0):
            if sockets:
                peg = cyl(1.16, 3.54, (x * sign, y, p.landing - 3.15))
            else:
                peg = cyl(1.0, 2.88, (x * sign, y, p.landing - 2.68))
                peg = cq.Workplane(obj=peg).edges("<Z").chamfer(0.33).val()
            parts.append(angled(peg, p))
    return parts


def parting(p):
    return angled(box(-p.half - 3, p.half + 3, -2, p.hi + 3, p.landing, p.q + 3), p)


def bezel(p):
    """Print the optional trim face-down, independently of the supporting
    shoulder. A one-piece surround would leave a large unbacked ledge.
    """
    assert not p.exposed
    outer = wedge(p).intersect(parting(p)).clean()
    window = rr(p.open_w, p.open_h, p.inner_radius, p.landing - 1, p.lip_depth + 2, 0, p.mid)
    trim = cut(outer, angled(window, p))
    trim = blend(trim, p.face_point(0, p.apron, p.q), 0.32)
    return join(trim, *registers(p))


def sole_shape(p, gap, z, thick):
    w = p.foot_width
    front = p.hatch_front
    rear = p.rear + 1
    length = rear - front
    return rr(w + 2 * gap, length + 2 * gap, 5 + gap, z, thick, 0, (front + rear) / 2)


def basic_shell(p):
    exterior = wedge(p)
    if not p.exposed:
        exterior = cut(exterior, parting(p), *registers(p, True))
    shell = cut(exterior, wedge(p, True), socket(p))
    # Ease the edge you touch. This also accommodates first layer spread.
    pt = p.face_point(0, p.mid - p.seat_height / 2, p.landing)
    shell = blend(shell, pt, 0.20)
    pocket = sole_shape(p, p.fit, -2, p.carrier_z + 2)
    window = rr(
        2 * (p.foot_width / 2 - 9.0),
        p.rear - p.hatch_front - 2,
        6,
        -3,
        26,
        0,
        (p.rear + p.hatch_front - 4) / 2,
    )
    rear = back(
        rr(
            2 * (p.port_half + p.fit),
            p.port_height + 14 + p.fit,
            4.0 + p.fit,
            -2,
            20,
            0,
            (p.port_height - 14 + p.fit) / 2,
        ),
        p,
    )
    pilots = [cyl(p.pilot3 / 2, 8.35, (x, y, p.carrier_z - 0.2)) for x, y in p.sole_fix]
    shell = cut(shell, pocket, window, rear, *pilots)
    return shell


def slot_centres(p):
    """Eight collinear starts. Each end lies on the sole or rear parallel.
    S is uphill along the face. The slots run along the face normal Q.
    """
    rim = p.vent_margin
    for i in range(8):
        u = p.mid + (i - 3.5) * p.vent_pitch
        front = p.landing - rim
        bottom = (p.underside + rim - p.s * u) / p.c
        aft = (p.c * u - p.run + rim) / p.s
        stop = max(bottom, aft)
        assert front > stop + 1.5, "Vent too short. Reduce margin or pitch"
        yield u, front, stop


def recess(p):
    """Five parallel offsets of the five faces, joined by tangent arcs.
    Use the true floor/rear intersection, never a diagonal between two slots.
    """
    slots = list(slot_centres(p))
    lo, front, left = slots[0]
    hi, _, right = slots[-1]

    def yz_at(u, q):
        return p.face_point(0, u, q)[1:]

    corner = (p.rear - p.vent_margin, p.underside + p.vent_margin)
    hull = [yz_at(lo, front), yz_at(hi, front), yz_at(hi, right), corner, yz_at(lo, left)]

    def outline(x, radius):
        return (
            cq.Workplane("YZ")
            .workplane(offset=x)
            .polyline(hull)
            .close()
            .offset2D(radius, kind="arc")
            .val()
        )

    start = p.half - p.grille_depth
    return cq.Solid.makeLoft(
        [outline(start, p.vent_border), outline(p.half + 1, p.vent_border + 1 + p.grille_depth)],
        ruled=True,
    )


def vent_tool(p):
    """Swept banks of round-ended vents. Their long axes run up the print."""
    holes = []
    for u, front, back_q in slot_centres(p):
        r = p.vent_radius
        shape = (
            cq.Workplane("YZ")
            .workplane(offset=-p.half - 3)
            .center(u, (front + back_q) / 2)
            .slot2D(front - back_q + 2 * r, 2 * r, 90)
            .extrude(p.w + 6)
            .val()
        )
        holes.append(angled(shape, p))
    return holes


def stiffeners(p):
    """Strengthen the bars from behind. Keep the 0.95 mm exterior reveal.
    Set the crossbar back one mm so the eight slot mouths stay continuous.
    """
    slots = list(slot_centres(p))
    x0 = p.half - p.wall - p.vent_backing
    x1 = p.half - p.wall + 0.32
    u0 = slots[0][0] - 3.2
    u1 = slots[-1][0] + 3.2
    # A rib added before the side wall reaches x0 would print in mid-air.
    # Start beyond the back of the Deck, with a full-width root at the wall.
    ramp_at = shoulder_run(p) + max(0, (p.seat_width / 2 - (p.half - p.wall)) / SIDE_DRAFT)
    q0 = p.landing - max(p.case_depth - p.lip_depth + 0.80, ramp_at + 0.50)

    def loc(u, q):
        return p.face_point(0, u, q)[1:]

    cheek = yz(
        [
            loc(u0, q0),
            loc(u1, q0),
            loc(u1, (p.c * u1 - p.run + 12) / p.s),
            (p.rear - 12, 12),
            loc(u0, (12 - p.s * u0) / p.c),
        ],
        x0,
        x1,
    )
    # Add a lead-in at the first new course so the thicker web grows out
    # from the existing cheek without needing a strip of support.
    shave = (
        cq.Workplane("XZ", origin=(0, 120, 0))
        .polyline(
            [(x0 - 1, q0 + 1), (x0 + p.vent_backing + 1, q0 + 1), (x0 - 1, q0 - p.vent_backing - 1)]
        )
        .close()
        .extrude(130)
        .val()
    )
    cheek = cut(cheek, angled(shave, p))
    d = p.vent_tie_at
    w = p.vent_tie_width
    tie = angled(
        box(
            x0,
            p.half - p.grille_depth - p.vent_tie_setback,
            slots[3][0] - p.vent_pitch / 2,
            u1 - 0.2,
            p.landing - d - w / 2,
            p.landing - d + w / 2,
        ),
        p,
    )
    return cheek, tie


def unibody(p, loaded=False):
    from grip import spring_seat
    from signature import receive

    shell = basic_shell(p)
    shell = spring_seat(p, shell, loaded=loaded)
    cheek, tie = stiffeners(p)
    shell = join(shell, cheek, cheek.mirror("YZ"))
    if p.grille_depth:
        panel = recess(p)
        shell = cut(shell, panel, panel.mirror("YZ"))
    shell = cut(shell, *vent_tool(p))
    # Pick only the inner wires of the show face. Slots have four edges,
    # regardless of how steep the face sits or how long the rear plate is.
    rims = []
    for face in shell.Faces():
        b = face.BoundingBox()
        if (
            b.xlen < 0.001
            and abs(abs(b.xmin) - (p.half - p.grille_depth)) < 0.001
            and face.geomType() == "PLANE"
            and len(face.innerWires()) == 8
        ):
            for wire in face.innerWires():
                rims.extend(wire.Edges())
    assert len(rims) == 64, len(rims)
    shell = cq.Workplane(obj=shell).newObject(rims).fillet(p.vent_fillet).val()
    shell = join(shell, tie, tie.mirror("YZ"))
    return receive(p, shell)
