"""Underside service assembly. The four exterior fasteners face the desk."""

from cadquery.selectors import NearestToPointSelector as At

from shapes import X, back, box, counter, cut, cyl, fil, join, rot, round_heel, rr, slot


def sole(p):
    """Integral sole and rear panel. The outer heel follows the same
    ramp and tangent arc as the shell. The inner return keeps its root thick.
    """
    z = p.carrier_z
    sole = box(-p.port_half, p.port_half, p.hatch_front, p.rear, p.hatch_z, p.port_height)
    sole = round_heel(p, sole)
    for d in (-1, 1):
        sole = fil(sole, At((d * p.port_half, p.hatch_front, z + 8)), 5)
    hollow = box(-p.half - 3, p.half + 3, p.hatch_front - 2, p.seam, z, p.port_height + 3)
    hollow = fil(hollow, At((0, p.seam, z)), p.heel_round - (z - p.hatch_z))
    sole = cut(sole, hollow)
    for d in (-1, 1):
        sole = fil(sole, At((d * p.port_half, p.rear - p.end_wall / 2, p.port_height)), 4)
    drivers = [
        rot(counter(x, -y, z - p.hatch_z), X, 180).translate((0, 0, z)) for x, y in p.sole_fix
    ]
    threaded = [cyl(p.pilot3 / 2, 6, (x, y, z - 5.4)) for x, y in p.base_fix]
    # The clearance pockets carry on past the pins throughout the slot travel.
    first, last = p.pins
    relief = [
        slot(
            x, (first + last) / 2, z - p.pin_pocket, z + 1, 4.6, (last - first) / 2 + p.slot_adjust
        )
        for x in (-p.header_span / 2, p.header_span / 2)
    ]
    pads = []
    if p.pad_depth:
        pads = [
            cyl(p.pad_diameter / 2 + 0.25, p.pad_depth + 1, (x, y, p.hatch_z - 1))
            for x, y in p.feet
        ]
    return cut(sole, *drivers, *threaded, *relief, *pads, port_tool(p), tail_port(p))


def port_tool(p):
    """Stepped silhouette around the actual board end, including the PCB.
    A perforation for just the two connectors would foul the board.
    """
    r = p.port_gap
    w = p.heel_round

    def shape(width, lo, hi, radius):
        return back(rr(width, hi - lo, radius, -2, w + 6, 0, (lo + hi) / 2), p)

    jack = shape(p.jack_width + 2 * r, p.top - 0.3, p.top + p.jack_height + r, 0.7)
    pcb = shape(p.pcb_w + 2 * r, p.pcb_z - r, p.top + r, 0.40)
    # Retain the full LED window, bring the sill up to the socket body.
    usb = shape(18.5, p.usb_z - 3.35 / 2 - p.usb_lower_gap, p.pcb_z + 0.15, 0.62)
    return join(jack, pcb, usb)


def tail_port(p):
    # Feed the smaller plug through before connecting, allowance for jacket flex.
    tool = rr(
        p.return_w, p.return_h, 4.2, -2, p.heel_round + 5, p.exit_side * p.return_x, p.usb_z + 1.5
    )
    return back(tool, p)
