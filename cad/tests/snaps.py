"""Snap and opening checks in millimetres. Rigid clearances, no material model."""

import argparse
from math import pi
from pathlib import Path

from _project import ROOT
from carrier import blade_x, head_length, latch_stations
from model import face_down
from parameters import Design
from references import electronics
from shapes import X, box, group, rot
from shell import slot_centres
from signature import key_edges
from verify import clear, common, require, step


def badge(p, path):
    tile = step(path / "custom" / "Custom_Blank.step")
    g = step(path / "step" / "gauges" / "T2_Receiver.step")
    ring = rot(g.translate((0, p.hi, -15.5)), X, 90)
    q = step(path / "step" / "parts" / "05_Keepers.step")
    keys = rot(face_down(q, p).translate((0, p.hi, -p.badge_at)), X, 90)
    require(len(keys.Solids()) == 2, "Both keys required")
    clear(keys, ring, "Keys seated")
    clear(keys, tile, "Both post necks clear")
    for d in (0, -0.3, -1, -2, -4, -6, -8, -10, -12):
        clear(tile.translate((0, 0, d)), ring, "Full lug entry")
    # Only the chamfered face locates the tile. The post slots have margin.
    for sign in (-1, 1):
        for axis in ((p.badge_fit + 0.07, 0, 0), (0, p.badge_fit + 0.07, 0)):
            v = tuple(sign * t for t in axis)
            require(common(tile.translate(v), ring) > 0.001, "missing seat register")
    require(common(tile.translate((0, 0, 0.06)), ring) > 5, "positive front stop")
    clear(keys, tile.translate((0, 0, -p.lock_play + 0.02)), "Nominal end play")
    pulled = tile.translate((0, 0, -p.lock_play - 0.14))
    for k in keys.Solids():
        require(common(k, pulled) > 0.05, "Both independent keys must retain the tile")
        require(common(k.translate((0, 0.95, 0)), tile) > 0.005, "missing fork detent")
    # Rigid envelope checks. Move just the detent ends out by 0.32 mm as
    # a conservative check of the side guides. No spring force prediction.
    masks = []
    tips = []
    for side in (-1, 1):
        for jaw in (-1, 1):
            cx = side * p.catch_x
            lo, hi = sorted([cx + jaw * 1.5, cx + jaw * 6])
            window = box(lo, hi, -9, 4, p.roof_t - 0.05, p.roof_t + p.lock_thickness + 0.05)
            masks.append(window)
            tips.append(keys.intersect(window).translate((jaw * 0.32, 0, 0)))
    opened = group([keys.cut(*masks), *tips])
    clear(keys.translate((0, 10.5, 0)), tile, "entry above both heads")
    for y in (0, 0.8, 1.8, 3, 4, 5, 6.4, 8, 9.5, 10.5):
        shifted = opened.translate((0, y, 0))
        clear(shifted, tile, f"fork passage {y:.2f}")
        clear(shifted, ring, f"guide passage {y:.2f}")
    # Once on the seat, the guides limit side spread before the head can escape.
    room = key_edges(p)[1] - p.catch_x - keys.Solids()[0].BoundingBox().xlen / 2
    require(0.32 < room < p.lug_cap - 0.25, "side rail spacing")
    print(
        f"Two flat keepers, full insertion and detent clearance. Free travel {p.lock_play:.2f} mm, rail stop {room:.3f} mm."
    )


def board(p, sled, pan):
    parts = electronics(p)
    board = group(x.world for x in parts)
    pcb = parts[0].world
    clear(sled, board, "Seated electronics")
    # Bring each tooth over the PCB edge. Check relaxed retention separately
    # from a rigid keep-out sweep of the flexed head. No estimate of click force.
    # Each tower has a continuous, broad load path from the bed.
    for y in latch_stations(p):
        for sign in (-1, 1):
            x0, x1 = sorted((sign * (blade_x(p) - 0.73), sign * (blade_x(p) + p.clip_web + 1.33)))
            column = box(
                x0,
                x1,
                y - head_length(p) / 2 + 0.01,
                y + head_length(p) / 2 - 0.01,
                p.carrier_z + 0.01,
                p.top,
            )
            require(column.Volume() - common(sled, column) < 1e-4, "Missing tower section")
    # Check both ends of each channel between the underside and its lead-in.
    first, last = p.pins
    for side in (-1, 1):
        for station in (
            first + 0.1,
            first + 2 * p.header_pitch,
            last - 3 * p.header_pitch,
            last - p.header_pitch,
        ):
            for face in (-1, 1):
                for margin in (-0.02, 0.02):
                    x = side * p.header_span / 2 + face * (p.pin_well / 2 + margin)
                    require(
                        sled.isInside((x, station, p.carrier_z + 3.1)) == (margin > 0), "pin lands"
                    )
    masks = []
    teeth = []
    for y in latch_stations(p):
        for d in (-1, 1):
            b = box(
                p.pcb_w / 2 - 1,
                p.pcb_w / 2 + 7,
                y - head_length(p) / 2 - 0.02,
                y + head_length(p) / 2 + 0.02,
                p.pcb_z - 1.15,
                p.top + 4,
            )
            if d < 0:
                b = b.mirror("YZ")
            tooth = sled.intersect(b)
            masks.append(b)
            require(
                common(tooth, pcb.translate((0, 0, p.clip_play + 0.23))) > 0.15, "tooth misses edge"
            )
            teeth.append(tooth.translate((d * (p.clip_lip + 0.12), 0, 0)))
    rest = sled.cut(*masks)
    opened = group([rest, *teeth])
    for h in (0, 0.25, 1.3, 2.1, 3.4, 4.4, 5.5, 7, 9, 13):
        clear(opened, board.translate((0, 0, h)), f"vertical PCB travel {h}")
    for h in (6.6, 10, 14):
        clear(sled, board.translate((0, 0, h)), f"approach {h}")
    # Mount to the loose carrier first. Lower ahead of the back wall,
    # then slide rearward into the cutouts and install the four M3 screws.
    kit = group([board, sled])
    run = p.end_wall + 0.8
    for z in (25, 18, 8, 2, 0):
        clear(pan, kit.translate((0, -run, z)), f"carrier drop {z}")
    for y in (-run, -3, -1.5, -0.4, 0):
        clear(pan, kit.translate((0, y, 0)), f"slide {y}")
    print(
        f"Four catches engage. Simulated open travel {p.clip_lip + 0.12:.2f} per side. Board and carrier paths clear."
    )
    # Check the whole opening across a narrow strip at the LED height.
    led = box(-9.24, 9.24, p.seam - 2, p.rear + 3, p.usb_z - 0.21, p.usb_z + 0.21)
    clear(pan, led, "18.5 LED aperture")
    usb = next(k.world for k in parts if k.name == "Ref_USB")
    require(abs(pan.distance(usb) - p.usb_lower_gap) < 0.005, "USB sill gap")
    print(f"USB sill clearance {pan.distance(usb):.3f}, LED slot unchanged")


def vents(p, shell):
    raw = 0
    free = 0
    spans = []
    for i, (u, f, b) in enumerate(slot_centres(p)):
        start = p.landing - f - p.vent_radius
        end = p.landing - b + p.vent_radius
        area = 2 * p.vent_radius * (f - b) + pi * p.vent_radius**2
        raw += area
        free += area
        cut = p.vent_tie_at
        # Probe both faces down the centreline. The tie is hidden behind the mouth.
        for d in (-1, 1):

            def wall(x, at, d=d, u=u):
                return shell.isInside(p.face_point(d * x, u, p.landing - at), 1e-5)

            skin = p.half - p.grille_depth
            inner = skin - p.vent_tie_setback - 0.55
            require(not wall(skin - 0.45, (start + end) / 2), "mouth interrupted")
            if i >= 3:
                require(wall(inner, cut) and not wall(skin - 0.45, cut), "tie missing or flush")
                for h in (-1, 1):
                    require(
                        not wall(inner, cut + h * (p.vent_tie_width / 2 + 0.24)), "tie too wide"
                    )
            else:
                require(not wall(inner, (start + end) / 2), "short slot obstructed")
        if i >= 3:
            free -= 2 * p.vent_radius * p.vent_tie_width
            spans.extend([cut - p.vent_tie_width / 2 - start, end - cut - p.vent_tie_width / 2])
        else:
            spans.append(end - start)
    require(min(spans) > 0 and max(spans) < 29, "Check brace position and height")
    print(
        f"Vent nominal straight-through area per side {free:.1f} (mouth {raw:.1f}), max span {max(spans):.2f}"
    )


def run(path):
    p = Design.load(path / "design.json")
    src = path / "step" / "parts"
    badge(p, path)
    board(p, step(src / "04_Carrier.step"), step(src / "03_Chassis.step"))
    vents(p, step(src / "01_Monocoque.step"))
    print("PASS")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", nargs="?", type=Path, default=ROOT)
    run(parser.parse_args().folder)
