"""Critical dimensions, millimetres. See docs/Fit.md before changing hardware."""

import json
from dataclasses import asdict, dataclass
from math import atan, cos, radians, sin, tan
from pathlib import Path


@dataclass(frozen=True)
class Design:
    # Elgato Scissor Keys. The underside of the faceplate is the seating datum.
    exposed: bool = True
    fascia_overlap: float = 0.08
    deck_width: float = 117.686
    deck_height: float = 83.986
    deck_total: float = 31.527
    case_depth: float = 30.245
    lip_depth: float = 7.854
    seat_width: float = 113.35
    seat_height: float = 79.70
    shell_width: float = 113.20
    shell_height: float = 79.54
    # Face-down socket. Initial pad projection includes the running gap.
    pad_proud: float = 0.270
    spring_length: float = 26.0
    spring_web: float = 1.16
    spring_gap: float = 0.32
    shell_draft: float = 8.0
    recess_floor: float = 8.32
    key_pitch: float = 19.308
    key_row: float = -2.556
    side_gap: float = 0.5
    inner_radius: float = 4.6
    rail: float = 4.0
    apron: float = 11.4
    shoulder_height: float = 18.0
    angle: float = 49.7
    # Monocoque, tray and carrier
    rear: float = 129.0
    back_height: float = 41.80
    wall: float = 4.85
    roll: float = 9.0
    crown: float = 12.0
    toe_round: float = 9.5
    tray_length: float = 77.0
    heel_round: float = 11.0
    underside: float = 1.2
    face_skin: float = 5.2
    grille_depth: float = 0.95
    end_wall: float = 3.6
    port_height: float = 36.0
    port_half: float = 47.0
    foot_width: float = 94.0
    fit: float = 0.30
    vent_pitch: float = 6.2
    vent_margin: float = 16.65
    vent_border: float = 5.4
    vent_radius: float = 1.10
    vent_fillet: float = 0.24
    vent_tie_at: float = 35.8
    vent_tie_width: float = 3.8
    vent_tie_setback: float = 1.0
    vent_backing: float = 0.65
    # Snap badge. Positive local Z points into the body.
    badge_w: float = 64.0
    badge_h: float = 16.0
    badge_corner: float = 3.4
    badge_at: float = 35.0
    badge_t: float = 1.92
    badge_fit: float = 0.18
    artwork_t: float = 0.84  # 0.30 mm first layer plus three at 0.18 mm
    catch_x: float = 26.65
    lug_width: float = 4.10
    lug_length: float = 6.40
    lug_cap: float = 1.02
    lug_y_gap: float = 0.85
    lock_thickness: float = 2.64
    lock_play: float = 0.14
    roof_t: float = 5.40
    cable_lane: float = 3.4
    pilot3: float = 2.6
    carrier_z: float = 7.0
    carrier_thickness: float = 2.8
    mount_half: float = 27.0
    slot_adjust: float = 1.4
    # Waveshare ESP32-S3-POE-ETH-M, component side up, both connectors at rear
    pcb_l: float = 72.8
    pcb_w: float = 21.0
    pcb_t: float = 1.6
    pcb_z: float = 16.0
    hole_span: float = 18.25
    hole_start: float = 1.58
    hole_pitch: float = 54.15
    # Keep both existing tray screw patterns. The PCB drops onto short pegs.
    locator_d: float = 1.28
    locator_h: float = 1.22
    board_bore: float = 1.66
    clip_web: float = 2.26
    clip_lip: float = 0.52
    clip_play: float = 0.14
    clip_root: float = 1.6
    usb_lower_gap: float = 0.62
    header_pitch: float = 2.54
    header_n: int = 20
    header_span: float = 17.78
    header_last: float = 19.87
    header_plastic: float = 2.54
    pin_drop: float = 9.0
    pin_well: float = 0.95
    pin_pocket: float = 2.2
    pad_diameter: float = 12.0
    pad_depth: float = 0.5
    hat_height: float = 19.5
    hat_length: float = 39.0
    # Estimated projection from PCB end. Fit jig sets the usable common plane.
    projection_rj: float = 0.6
    projection_usb: float = 0.6
    set_back: float = 0.6
    usb_below: float = 1.7
    jack_width: float = 16.2
    jack_height: float = 13.6
    port_gap: float = 0.55
    # USB-C return. exit_side controls only the board-side turn and return port.
    exit_side: int = 1
    return_w: float = 20.0
    return_h: float = 13.2
    lead_x: float = 34.0
    lead_d: float = 3.8
    elbow_out: float = 11.5
    elbow_run: float = 17.0
    cable_radius: float = 15.0
    socket_from_top: float = 27.017
    socket_depth: float = 11.72
    socket_x: float = -28.50
    deck_elbow: float = 32.6
    plug_width: float = 10.6
    plug_thickness: float = 5.8
    straight_len: float = 17.0
    straight_end: bool = False

    @property
    def a(self):
        return radians(self.angle)

    @property
    def c(self):
        return cos(self.a)

    @property
    def s(self):
        return sin(self.a)

    @property
    def t(self):
        return tan(self.a)

    @property
    def open_w(self):
        return self.deck_width + 2 * self.side_gap

    @property
    def open_h(self):
        return self.deck_height + 2 * self.side_gap

    @property
    def w(self):
        return (
            self.deck_width - 2 * self.fascia_overlap
            if self.exposed
            else self.open_w + 2 * self.rail
        )

    @property
    def h(self):
        return self.open_h + self.apron + self.rail

    @property
    def q(self):
        return self.landing + self.lip_depth

    @property
    def body_allowance(self):
        return self.q - self.case_depth

    @property
    def socket_q(self):
        return self.landing - self.socket_depth

    @property
    def landing(self):
        # Local normal coordinate of the underside of the faceplate.
        return (self.shoulder_height - self.s * self.low_edge) / self.c

    @property
    def toe(self):
        # Common origin independent of the front trim. Resolve from the rear.
        return self.rear - (self.high_edge - self.s * self.back_height) / self.c

    @property
    def run(self):
        return self.rear - self.toe

    @property
    def seam(self):
        return self.rear - self.end_wall

    @property
    def half(self):
        return self.w / 2

    @property
    def heel(self):
        return (self.hi - self.c * self.run) / self.s

    @property
    def hatch_front(self):
        return self.rear - self.tray_length

    @property
    def hatch_z(self):
        return self.underside

    @property
    def sole_fix(self):
        return [
            (d * (self.foot_width / 2 - 5.0), y)
            for d in (-1, 1)
            for y in (self.hatch_front + 10.0, self.rear - 23)
        ]

    @property
    def feet(self):
        return [
            (d * (self.foot_width / 2 - 18.5), y)
            for d in (-1, 1)
            for y in (self.hatch_front + self.pad_diameter / 2 + 1.6, self.rear - 32)
        ]

    @property
    def base_fix(self):
        return [(d * self.mount_half, self.rear - y) for d in (-1, 1) for y in (46.0, 23.0)]

    @property
    def nose(self):
        return self.rear - self.set_back

    @property
    def tip(self):
        return self.nose - self.pcb_l

    @property
    def top(self):
        return self.pcb_z + self.pcb_t

    @property
    def usb_z(self):
        return self.pcb_z - self.usb_below

    @property
    def return_x(self):
        # Centre the throat on the curved cable where it crosses the panel.
        delta = max(0, self.cable_radius - self.elbow_out - self.projection_usb + self.set_back)
        offset = self.cable_radius - (self.cable_radius**2 - delta**2) ** 0.5
        return self.lead_x - offset / 2

    @property
    def pins(self):
        rear = self.nose - self.header_last
        return rear - (self.header_n - 1) * self.header_pitch, rear

    @property
    def holes(self):
        return [(sign * self.hole_span / 2, self.tip + self.hole_start) for sign in (-1, 1)]

    @property
    def mid(self):
        return self.apron + self.open_h / 2

    @property
    def socket_s(self):
        return self.apron + self.side_gap + self.deck_height - self.socket_from_top

    def face_point(self, x, s, q=0):
        """Map local cradle X, uphill, normal into desk coordinates."""
        return (x, self.toe + self.c * s - self.s * q, self.s * s + self.c * q)

    @property
    def rim_q(self):
        return self.q - self.lip_depth if self.exposed else self.q

    @property
    def low_edge(self):
        return self.mid - self.deck_height / 2 + self.fascia_overlap

    @property
    def high_edge(self):
        return self.mid + self.deck_height / 2 - self.fascia_overlap

    @property
    def lo(self):
        return self.low_edge if self.exposed else 0.0

    @property
    def hi(self):
        return self.high_edge if self.exposed else self.h

    @property
    def roof_slope(self):
        # True face normal. Both returns and every slot use this same axis.
        return self.c / self.s

    def roof_z(self, y):
        return self.heel + (self.rear - y) * self.roof_slope

    def verify(self):
        assert 0 <= self.pad_proud <= 0.34
        assert (
            min(self.w - self.seat_width, self.hi - self.lo - self.seat_height) / 2
            > self.spring_web + self.spring_gap + 0.56
        )
        assert (
            self.seat_width - self.shell_width >= 0.12
            and self.seat_height - self.shell_height >= 0.12
        )
        assert self.vent_pitch - 2 * self.vent_radius - 2 * self.vent_fillet >= 2.8
        assert self.vent_tie_setback + 1.5 < self.wall + self.vent_backing - self.grille_depth
        assert 0.10 <= self.badge_fit <= 0.35
        # Retain the tested V3 backing depth, including the centre of the D.
        assert 0 < self.artwork_t and self.badge_t - self.artwork_t >= 1.08 - 1e-9
        assert 0.07 <= self.lock_play <= 0.30 and 0.5 <= self.lug_y_gap <= 1.15
        assert 3.6 < self.lug_width <= 4.5 and 2.3 <= self.lock_thickness <= 3.0
        assert 0.88 <= self.lug_cap <= 1.15 and 5.6 <= self.lug_length <= 6.6
        assert 2.8 <= self.cable_lane < self.roof_t and self.cable_lane - self.badge_t > 1.35
        assert self.badge_at - self.badge_h / 2 > self.case_depth - self.lip_depth + 2
        assert self.badge_w / 2 > self.catch_x + 3.5
        assert self.badge_h >= 13.5 and self.badge_w >= 58.0
        assert 0.28 <= self.clip_lip <= 0.70 and 0.08 <= self.clip_play <= 0.32
        assert self.locator_d == 0 or 0.95 <= self.locator_d <= self.board_bore - 0.24
        assert 0.65 <= self.locator_h <= self.pcb_t - 0.1
        assert self.board_bore < self.pcb_w - self.hole_span - 0.15
        assert 1.75 <= self.clip_web <= 2.55
        assert self.usb_lower_gap < 1.57
        assert self.usb_lower_gap >= 0.30
        assert 0 < self.pin_pocket <= 3.0
        assert 6 <= self.pad_diameter <= 14 and 0 <= self.pad_depth < 1.6
        assert 0.12 <= self.fit <= 0.55
        assert 4.0 <= self.wall <= 5.0 and self.roll > self.wall + 1.0
        assert self.lip_depth > 0 and self.face_skin >= 3.2
        assert 0 < self.elbow_out + self.projection_usb - self.set_back
        assert 0 < self.cable_radius < self.lead_x - self.elbow_run
        assert 0.85 <= self.pin_well <= 1.40
        assert 1.0 < self.lead_d < self.return_w - 1
        assert self.return_h / 2 < self.usb_z - self.carrier_z
        assert self.port_half == self.foot_width / 2
        assert self.w - self.seat_width > 2.65 and self.w > self.foot_width + 2 * self.roll
        assert 0.03 <= self.fascia_overlap <= 0.35
        assert self.case_depth <= self.deck_total - 0.8 and self.case_depth > 16
        assert self.shell_width < self.seat_width < self.deck_width - 1
        assert self.shell_height < self.seat_height < self.deck_height - 1
        assert 2.5 <= self.lip_depth <= 9
        assert self.exit_side in (-1, 1)
        assert 0.15 <= self.side_gap <= 1.5
        assert self.apron >= 10 and self.rail >= 3.65
        assert 45 <= self.angle <= 53
        assert (
            self.heel - self.port_height
            > self.crown * tan(atan(self.roof_slope) / 2) + self.fit + 0.65
        )
        assert self.end_wall >= 3.0
        assert self.carrier_z - self.hatch_z > 5.5
        assert self.pcb_z - self.pin_drop > self.carrier_z - self.pin_pocket + 0.3
        assert self.pcb_z - self.header_plastic > self.carrier_z + self.carrier_thickness + 1.5
        assert self.tip > self.hatch_front + 1.65 + self.slot_adjust
        assert self.top + self.hat_height < self.heel + 4
        assert self.return_x + self.return_w / 2 < self.port_half - 2.25
        assert self.return_x - self.return_w / 2 > 13
        assert self.return_w >= self.lead_d + 1.6
        assert self.end_wall > self.set_back + 0.9
        assert self.q < 40.0
        assert 16.0 <= self.shoulder_height <= 30.0
        assert self.grille_depth == 0 or 0.6 <= self.grille_depth <= min(self.wall - 1.95, 1.2)
        assert abs(self.socket_x) > self.straight_len > 10
        assert self.socket_depth - self.recess_floor > self.plug_thickness / 2
        assert self.plug_width < self.return_w - 1 and self.plug_thickness < self.return_h - 1
        assert 6.0 <= self.toe_round <= 23.0
        if self.exposed:
            _, y, z = self.face_point(0, self.lo, self.rim_q)
            foot_start = y + (z - self.underside) / self.roof_slope
            tangent = self.toe_round * tan(atan(self.roof_slope) / 2)
            assert foot_start + tangent + self.fit < self.hatch_front, (
                "Move tray rearward or shorten toe radius"
            )
        return self

    @classmethod
    def load(cls, path=None):
        data = {} if path is None else json.loads(Path(path).read_text())
        return cls(**data).verify()

    def save(self, path):
        Path(path).write_text(json.dumps(asdict(self), indent=2) + "\n")
