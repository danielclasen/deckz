"""Shoulder springs in the cradle's face plane. No hardware or adhesives."""

from shapes import Z, angled, cut, edges, join, rot, rr, yz


def pressure_tools(p):
    """Four opposed pairs. A relief behind the edge leaves a shallow leaf.
    Local X is tangent to the seat, positive Y points into the wall, and
    positive Z rises from the shoulder in the printing direction.
    """
    web = p.spring_web
    wall = web + p.spring_gap
    w = p.spring_length
    # The slot can be cleared from the mouth. The small gap reopens to
    # the main pocket at depth 4.62 and closes on a 45 degree ramp.
    slit = rr(w, p.spring_gap, p.spring_gap / 2 - 0.012, -0.30, 5.3, 0, (wall + web) / 2)
    release = yz([(-0.6, 4.62), (wall, 4.62), (wall, 5.40), (-0.6, 6.0 + wall)], -w / 2, w / 2)
    slit = join(slit, release)
    # A gentle ramp starts beyond the first-layer edge break and keeps the
    # pad clear of the shoulder. The inner end relaxes into the pocket.
    h = p.pad_proud
    pad = yz(
        [(0.21, 0.41), (0.0, 0.41), (-h, 1.52), (-h, 2.13), (0.0, 3.98), (0.21, 3.98)], -2.85, 2.85
    )
    pad = edges(pad, "|X").filter(lambda e: e.Center().y < -1e-4).fillet(0.48).val()
    return slit, pad


def leaves(p):
    if not p.pad_proud:
        return [], []
    slot, bump = pressure_tools(p)
    slots = []
    bumps = []
    for angle, width, spacing in [
        (0, p.seat_height, 24),
        (180, p.seat_height, 24),
        (90, p.seat_width, 16),
        (-90, p.seat_width, 16),
    ]:
        for sign in (-1, 1):

            def pos(shape, offset=sign * spacing, span=width, turn=angle):
                edge = rot(shape.mirror("XY").translate((offset, span / 2, 0)), Z, turn)
                return angled(edge.translate((0, p.mid, p.landing)), p)

            slots.append(pos(slot))
            bumps.append(pos(bump))
    return slots, bumps


def spring_seat(p, body, loaded=False):
    """Loaded view suppresses the small contact crowns, never the outer walls."""
    if not p.pad_proud:
        return body
    slots, bumps = leaves(p)
    relieved = cut(body, *slots)
    return relieved if loaded else join(relieved, *bumps)
