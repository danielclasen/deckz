"""Flat, top-loading PCB cradle. Flexures run in XY along the printed roads."""

from cadquery.selectors import NearestToPointSelector as At

from shapes import box, cq, cut, cyl, fil, join, rr, slot


def mounts(p):
    return sorted({y for x, y in p.base_fix})


def latch_stations(p):
    first, last = p.pins
    return (first + 1.0 * p.header_pitch, last - 3.75 * p.header_pitch)


def blade_x(p):
    return p.pcb_w / 2 + 2.30


def head_length(p):
    return 2.32 * p.header_pitch


def clip_shape(p, y):
    """Broad, solid paddle from bed to release ledge. The spring runs
    along Y. The short shoulder on the inside captures only the PCB edge.
    """
    inside = p.pcb_w / 2
    toe = inside - p.clip_lip
    upright = inside + 0.23
    a = blade_x(p) - 0.74
    b = blade_x(p) + p.clip_web + 1.34
    ledge = p.top + p.clip_play
    z = p.carrier_z
    length = head_length(p)
    # Keep a nearly flat positive stop under the nose. The lead-in at the
    # bottom moves in by less than one perimeter on the first stop course.
    xz = [
        (a, z),
        (b, z),
        (b, ledge + 1.48),
        (b - 0.54, ledge + 2.02),
        (upright + 0.75, ledge + 2.02),
        (toe, ledge + 0.68),
        (toe, ledge + 0.27),
        (inside - p.clip_lip * 0.56, ledge),
        (inside + 0.025, ledge),
        (upright, ledge - 0.26),
        (upright, p.pcb_z - 1.00),
        (a, p.pcb_z - 1.00 - (a - upright) * 1.08),
    ]
    part = (
        cq.Workplane("XZ", origin=(0, y + length / 2, 0)).polyline(xz).close().extrude(length).val()
    )
    part = fil(part, At((b, y, ledge + 1.48)), 0.54)
    part = fil(part, At((upright + 0.75, y, ledge + 2.02)), 0.52)
    part = fil(part, At((toe, y, ledge + 0.68)), 0.15)
    part = fil(part, At((a, y, p.pcb_z - 1.00 - (a - upright) * 1.08)), 0.63)
    return part


def flexures(p):
    """Positive-X pair with a central anchor. Both are free of the rails."""
    a = blade_x(p)
    b = a + p.clip_web
    front, rear = latch_stations(p)
    z = p.carrier_z
    anchor = mounts(p)[0]
    arm = box(a, b, front, rear, z, z + 6.85)
    anchor_body = rr(5.8, 5.65, 1.28, z, 6.85, (a + b) / 2, anchor - 2.40)
    arm = join(arm, anchor_body, clip_shape(p, front), clip_shape(p, rear))
    for cx in (a, b):
        for y in (anchor - 5.225, anchor + 0.425):
            arm = fil(arm, At((cx, y, z + 3.45)), p.clip_root)
        for y in (front + head_length(p) / 2, rear - head_length(p) / 2):
            arm = fil(arm, At((cx, y, z + 3.45)), 0.63 if cx == a else 1.04)
    return arm


def channel(p, cx):
    """Funnel both rows into close parallel lands. Keep a wide, unobstructed
    mouth at the spacer and relief below the metal tips in the sole.
    """
    first, last = p.pins
    above = p.pcb_z - p.header_plastic
    a = p.pin_well / 2
    b = 0.98
    flare = above - (b - a) * 1.5
    bottom = p.carrier_z
    outline = [
        (-a - 0.22, bottom - 1),
        (a + 0.22, bottom - 1),
        (a + 0.22, bottom),
        (a, bottom + 0.39),
        (a, flare),
        (b, above),
        (b, above + 1),
        (-b, above + 1),
        (-b, above),
        (-a, flare),
        (-a, bottom + 0.39),
        (-a - 0.22, bottom),
    ]
    entry = (
        cq.Workplane("XZ", origin=(cx, last + 1, 0))
        .polyline(outline)
        .close()
        .extrude(last - first + 2)
        .val()
    )
    # Three guide pins per end, with extra space between them for row
    # straightness. Ease the step along Y as well as the top of the rail.
    lo, hi = first + 2.55 * p.header_pitch, last - 3.55 * p.header_pitch
    field = a + 0.145
    cutout = [
        (-a + 0.03, lo),
        (a - 0.03, lo),
        (field, lo + 0.60),
        (field, hi - 0.60),
        (a - 0.03, hi),
        (-a + 0.03, hi),
        (-field, hi - 0.60),
        (-field, lo + 0.60),
    ]
    center = (
        cq.Workplane("XY", origin=(cx, 0, bottom - 1))
        .polyline(cutout)
        .close()
        .extrude(above - bottom + 2)
        .val()
    )
    return join(entry, center)


def locators(p):
    """One round and one relieved pilot. Neither is load-bearing in tension."""
    if p.locator_d == 0:
        return []
    out = []
    for x, y in p.holes:
        radius = p.locator_d / 2
        peg = join(
            cyl(radius, p.locator_h - 0.23, (x, y, p.pcb_z - 0.10)),
            cq.Solid.makeCone(radius, radius - 0.18, 0.33, (x, y, p.pcb_z + p.locator_h - 0.33)),
        )
        if x > 0:
            peg = peg.intersect(
                box(
                    x - radius + 0.075,
                    x + radius - 0.075,
                    y - 1.5,
                    y + 1.5,
                    p.pcb_z - 0.3,
                    p.top + 1,
                )
            )
        out.append(peg)
    return out


def core(p):
    z, th = p.carrier_z, p.carrier_thickness
    first, last = p.pins
    above = p.pcb_z - p.header_plastic
    a = p.header_span / 2
    width = 2 * (p.mount_half + 5.0)
    front, rear = latch_stations(p)
    # End stops set insertion depth, header spacers rest on ledges.
    rail = box(a - 2.45, a + 2.45, p.tip - 1, last - 1.55, z, above)
    guide = box(
        p.pcb_w / 2 + 0.32,
        p.pcb_w / 2 + 1.50,
        front + head_length(p) / 2 + 1.13,
        rear - head_length(p) / 2 - 1.13,
        z,
        p.pcb_z + 0.85,
    )
    ax = p.hole_span / 2
    post = box(ax - 2.65, ax + 2.65, p.tip - 1.4, first - 1.6, z, p.pcb_z)
    stop = box(ax - 2.65, ax + 2.65, p.tip - 1.65, p.tip - 0.28, z, p.top + 0.25)
    rail = join(rail, guide, post, stop)
    arm = flexures(p)
    straps = [rr(width, 10.4, 2.4, z, th, 0, y) for y in mounts(p)]
    # Let the second leaf leave the strap early. Keep the centre seating
    # face continuous and preserve the original ±1.4 mm adjustment.
    anchor = mounts(p)[0]
    x = blade_x(p)
    notch = box(x - 0.63, x + p.clip_web + 1.7, anchor + 0.42, anchor + 7, z - 1, z + th + 1)
    straps[0] = cut(straps[0], notch, notch.mirror("YZ"))
    s = join(*straps, rail, rail.mirror("YZ"), arm, arm.mirror("YZ"), *locators(p))
    cuts = [slot(x, y, z - 1, z + th + 1, 3.55, p.slot_adjust) for x, y in p.base_fix]
    cuts.extend(channel(p, sign * a) for sign in (-1, 1))
    return cut(s, *cuts)
