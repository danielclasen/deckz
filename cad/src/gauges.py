"""Small fit prints. Cut directly from the final oriented parts."""

from shapes import box, cut, cyl, rr
from signature import blank


def seat_ring(p, shell):
    """Keep the entire contact perimeter and the relief ramps."""
    return shell.intersect(box(-p.half - 1, p.half + 1, -p.hi - 1, 1, -1, 14.50)).clean()


def samples(p, parts):
    shell = parts[0].build
    ring = seat_ring(p, shell)
    # Keep both keeper lands and the tapered end of the opening. The bed faces the same edge as on the shell.
    h = p.badge_at
    w = p.badge_w / 2 + 3.0
    receiver = shell.intersect(
        box(-w, w, -p.hi - 1, -p.hi + p.roof_t + 2.50, h - 15.5, h + 15.5)
    ).clean()
    receiver = receiver.translate((0, 0, 15.5 - h))
    # Preserve the rear face and the transition into the sole.
    rear = (
        parts[2]
        .build.intersect(box(-p.half - 1, p.half + 1, -p.port_height - 1, 1, -1, p.heel_round + 3))
        .clean()
    )
    pilots = rr(28, 12, 2, 0, 13)
    pilots = cut(pilots, *(cyl((p.pilot3 + i * 0.10) / 2, 11, (i * 8, 0, 3)) for i in (-1, 0, 1)))
    # Small corner key on the smallest pilot end.
    pilots = cut(pilots, box(-15, -10, 3, 7, -1, 15))
    return [
        ("T1_Seat", ring),
        ("T2_Receiver", receiver),
        ("T3_Ports", rear),
        ("T4_Pilots", pilots),
        ("Custom_Blank", blank(p)),
    ]
