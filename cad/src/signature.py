"""Replaceable roof tile, independent of the graphic. Units are mm.

Tile coordinates are the print orientation. +Z points into the housing.
Looking at the finished roof reverses X. The letters are mirrored here once.
"""

from cadquery.selectors import NearestToPointSelector as At

from shapes import X, angled, box, cq, cut, edges, fil, group, join, poly, rot, rr, yz


def roof(p, part):
    """X to front-view right, Y uphill on roof, Z into roof."""
    return angled(rot(part, X, 90).translate((0, p.hi, p.landing - p.badge_at)), p)


def tile_outline(p, gap=0, tool=False):
    """Chamfer the whole hidden perimeter. Leaves only one short unsupported
    layer where the shell closes over the inset in the face-down orientation.
    """
    t = p.badge_t
    r = p.badge_corner + gap
    a = rr(p.badge_w + 2 * gap, p.badge_h + 2 * gap, r, -1 if tool else 0, t + (1 if tool else 0))
    return cq.Workplane(obj=a).edges(">Z").chamfer(t - 0.30).val()


def lug(p):
    """Rigid rectangular neck and a flared head. The post never has to bend.
    Two sloped shoulders accept a removable, separately printed spring fork.
    """
    neck = p.lug_width / 2
    top = neck + p.lug_cap
    # Match the ramp to the inside edge of a sliding keeper.
    start = p.roof_t + p.lock_thickness + p.lock_play
    end = start + p.lug_cap * 1.14
    profile = [
        (-neck, p.badge_t - 0.15),
        (neck, p.badge_t - 0.15),
        (neck, start),
        (neck + 0.32, start),
        (top, end),
        (top, end + 1.33),
        (top - 0.43, end + 1.76),
        (-top + 0.43, end + 1.76),
        (-top, end + 1.33),
        (-top, end),
        (-neck - 0.32, start),
        (-neck, start),
    ]
    return (
        cq.Workplane("XZ", origin=(p.catch_x, p.lug_length / 2, 0))
        .polyline(profile)
        .close()
        .extrude(p.lug_length)
        .val()
    )


def blank(p):
    """Plain badge, face down. Wide radiused feet distribute the pull."""
    post = lug(p)
    tile = join(tile_outline(p), post, post.mirror("YZ"))
    bases = edges(tile, "%LINE").filter(
        lambda e: (
            abs(e.Center().z - p.badge_t) < 0.001
            and abs(abs(e.Center().x) - p.catch_x) < p.lug_width / 2 + 0.1
            and abs(e.Center().y) <= p.lug_length / 2 + 0.05
            and e.Length() < p.lug_length + 0.2
        )
    )
    assert bases.size() == 8
    return bases.fillet(0.72).val()


def keeper(p):
    """One flat fork. Its prongs flex in XY, the strongest print plane.
    Fit from +Y, through the empty front, sliding toward the rear.
    """
    a = p.lug_width / 2
    b = p.lug_length / 2
    gap = 0.145
    inside = a + gap
    out = inside + 2.28
    stop = b + 0.23
    # The window in the crosspiece accepts the tip of a flat screwdriver.
    # A long return loop gives the detents room to move at the far end.
    loop = b + 4.22
    tip = -b - 3.1
    half = [
        (0, loop + 4.0),
        (out, loop + 4.0),
        (out, tip + 0.65),
        (out - 0.65, tip),
        (a + 0.84, tip),
        (a - 0.235, -b - 0.99),
        (a - 0.235, -b - 0.57),
        (inside, -b - 0.195),
        (inside, loop),
        (1.22, loop),
        (1.22, stop + 0.40),
        (0.82, stop),
        (0, stop),
    ]
    pts = half + [(-x, y) for x, y in reversed(half[1:-1])]
    k = poly(pts, 0, p.lock_thickness)
    for sign in (-1, 1):
        for x, y, r in [
            (inside, loop, 0.425),
            (out, loop + 4.0, 0.82),
            (a - 0.235, -b - 0.57, 0.16),
            (a - 0.235, -b - 0.99, 0.26),
            (a + 0.84, tip, 0.23),
        ]:
            k = fil(k, At((sign * x, y, p.lock_thickness / 2)), r)
    return cut(k, rr(out * 2 - 3.45, 1.87, 0.51, -1, p.lock_thickness + 2, 0, loop + 1.98))


def locks(p):
    """Two identical parts shown installed. +Y withdrawal toward the Deck."""
    k = keeper(p)
    return [k.translate((sign * p.catch_x, 0, p.roof_t)) for sign in (-1, 1)]


def artwork(p):
    """Original single-stroke-inspired lettering. All bars are solid.
    The default depth spans four layers at 0.30 mm first and 0.18 mm thereafter.
    """
    h = 7.8
    t = p.artwork_t

    def bar(x0, x1, y0, y1):
        return rr(x1 - x0, y1 - y0, 0.16, 0, t, (x0 + x1) / 2, (y0 + y1) / 2)

    # D has a straight spine so the counter is large even at 0.6 mm.
    outline = join(rr(8.35, h, 3.15, 0, t, 4.175, h / 2), bar(0, 4.1, 0, h))
    centre = join(
        rr(4.95, 4.40, 1.56, -0.1, t + 0.2, 4.175, h / 2),
        rr(2.45, 4.4, 0.15, -0.1, t + 0.2, 2.925, h / 2),
    )
    d = cut(outline, centre)
    e = [bar(10.08, 17.4, h - 1.68, h), bar(10.08, 16.53, 3.06, 4.74), bar(10.08, 17.4, 0, 1.68)]
    c = cut(
        rr(8.35, h, 3.3, 0, t, 23.21, h / 2),
        rr(4.95, 4.4, 1.6, -0.1, t + 0.2, 23.21, h / 2),
        box(23.21, 28.4, 1.74, h - 1.74, -0.1, t + 0.2),
    )
    k = bar(29.05, 30.77, 0, h)

    def glyph(points):
        return fil(poly(points, 0, t), "|Z", 0.12)

    arrow = glyph([(31.9, 3.9), (35.65, 7.8), (38.04, 7.8), (34.28, 3.9), (38.04, 0), (35.65, 0)])
    zed = glyph(
        [
            (39.65, h),
            (48.05, h),
            (48.05, 6.36),
            (42.57, 1.7),
            (48.05, 1.7),
            (48.05, 0),
            (39.49, 0),
            (39.49, 1.45),
            (44.96, h - 1.7),
            (39.65, h - 1.7),
        ]
    )
    return group([d, *e, c, k, arrow, zed]).translate((-24.025, -h / 2, 0)).mirror("YZ")


def badge_parts(p):
    """Matched cut and positive on the same print datum."""
    colour = artwork(p)
    return cut(blank(p), colour), colour


def window(p):
    """Oversize through slots. Roof closure chamfers reduce the final bridge
    to a 2.4 mm span. Neither end is used to locate the face.
    """
    half = p.lug_width / 2 + p.lug_cap + 0.32
    y = p.lug_length / 2 + p.lug_y_gap
    r = half - 1.20
    xy = [
        (-half, y - 0.36),
        (-half + 0.36, y),
        (half - 0.36, y),
        (half, y - 0.36),
        (half, -y),
        (half - r, -y - r),
        (-half + r, -y - r),
        (-half, -y),
    ]
    slot = poly(xy, p.badge_t - 0.12, p.roof_t + 2.5).translate((p.catch_x, 0, 0))
    return join(tile_outline(p, p.badge_fit, True), slot, slot.mirror("YZ"))


def key_edges(p):
    # Each leaf can deflect to clear its detent. A rail on the roof stops
    # either leaf from spreading far enough to slide over the post head.
    width = p.lug_width / 2 + 0.145 + 2.28 + 0.535
    return p.catch_x - width, p.catch_x + width


def fences(p):
    a, b = key_edges(p)
    z = p.roof_t
    section = [
        (11.25, z - 0.24),
        (11.25, z),
        (9.05, z + 1.62),
        (-7.20, z + 1.62),
        (-9.35, z),
        (-9.35, z - 0.24),
    ]
    inner = yz(section, a - 1.42, a)
    outer = yz(section, b, b + 1.42)
    return group([inner, outer, inner.mirror("YZ"), outer.mirror("YZ")])


def cable_recess(p):
    """Machine the duct out of the tapered throat and thick roof together.
    Close the duct with a ramp where the cable has peeled away.
    """
    drop = p.roof_t - p.cable_lane
    lane = key_edges(p)[0] - 1.46
    return yz(
        [
            (-9.0 - drop - 1.0, 18.0),
            (-9.0 - drop - 1.0, p.roof_t + 0.6),
            (-9.0, p.cable_lane),
            (p.badge_at - 7, p.cable_lane),
            (p.badge_at - 7, 18.0),
        ],
        -lane,
        lane,
    )


def brace(p):
    """Two ribs and a central spine between the left and right cable lanes."""
    # The elbow leads separate as they approach the rear. Follow that gap
    # with a widening rib under the centre of the badge. Narrow lanes stay
    # shallow where a lead may pass on either side. Ramp the first courses.
    land = poly(
        [(-2.2, 14), (2.2, 14), (14, -10), (14, -14), (-14, -14), (-14, -10)],
        p.cable_lane - 0.35,
        p.roof_t,
    )
    ramp = yz(
        [
            (14, p.cable_lane - 0.4),
            (14, p.cable_lane),
            (11, p.roof_t),
            (-15, p.roof_t),
            (-15, p.cable_lane - 0.4),
        ],
        -16,
        16,
    )
    spine = land.intersect(ramp)
    rib = yz(
        [
            (15.0, p.roof_t - 0.6),
            (15.0, p.roof_t),
            (10.7, 8.9),
            (-12.0, 8.9),
            (-15.9, p.roof_t),
            (-15.9, p.roof_t - 0.4),
        ],
        39.4,
        42.1,
    )
    return group([spine, rib, rib.mirror("YZ")])


def receive(p, body):
    relieved = cut(body, roof(p, cable_recess(p)), roof(p, window(p)))
    return join(relieved, roof(p, brace(p)), roof(p, fences(p)))
