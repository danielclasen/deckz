# deckz V3 · PoE stand

![Daylight render of the stand on a walnut desk beside a keyboard](images/desk.jpg)

The exposed face registers on the underside of the Deck faceplate.
The housing is 117.53 × 101.41 × 80.60 mm without the Deck, feet or
cable. Both recessed grilles follow the angle of the seat.

* [Print and test the fit](Printing.md) before committing to the housing.
* [Check the parts list and assemble](Assembly.md) with the power off.
* Download the [manufactured parts assembly](step/deckz.step) for editing.
  Its six groups include the two forks and separate inlay regions. Use
  the raw download button in GitHub. Coordinates are in mm with +X right
  facing the keys, +Y toward the cables and +Z up.
* Start custom lettering from the [face-down blank](custom/Custom_Blank.step)
  or [generate a badge](Printing.md#custom-badge).

## Cable layout

| [Key side](images/front.jpg) | [Rear panel](images/rear.jpg) |
| --- | --- |
| ![Sample controls and the recessed side grille](images/front.jpg) | ![RJ45 over the orange USB elbow with the return on the left](images/rear.jpg) |

The short USB lead loops through the panel beside the jack. Only the
Ethernet cable runs back to the switch. [See the parts in the exploded view](images/stack.jpg).

![Rear desk render showing the Ethernet plug and short USB loop together](images/wired.jpg)

## Build the plates

Run from this directory with Python 3.12. The default [settings](design.json)
and [CadQuery sources](src/) need no external CAD files. Use a fresh output
directory for each design. Leave Python assertions enabled.

```sh
python3.12 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
python src/build.py --params design.json --out rebuilt
python tests/verify.py rebuilt --mechanics
python tests/snaps.py rebuilt
python tests/check_plates.py rebuilt
python tests/check_badge.py
python tests/support.py rebuilt
```

Open the three 3MFs in `rebuilt/print/`. The builder also writes
individual print meshes, gauges, assembled STEP parts, a local badge
assembly and an SVG. Keep the study assembly local. It adds simplified
hardware and cable envelopes for checking space. Only the manufactured
parts go into the production STEP. Alternate styles in the generator
are outside this build guide.

The checks compare STEP solids and volumes, mesh closure, face directions,
screw engagement, tray travel, hook and fork clearances, cable paths,
plate transforms, triangle data and inlay registration. Layer sections
approximate unsupported reach. They cannot predict spring force, adhesion,
cooling or retention over time. Repeat the fit tests after any adjustment.

## Design references

The shell, carrier, tile and geometric lettering are original deckz work.
Elgato Marketplace models informed the seat dimensions. See the
[Scissor Keys overview](https://www.elgato.com/us/en/explorer/products/stream-deck/stream-deck-scissor-keys-overview/)
and [Waveshare board drawing](https://www.waveshare.com/w/upload/d/d1/ESP32-S3-ETH-details-size.png).
The [Ramses housing](https://github.com/scubadam/ramses-waveshare-poe-base)
served as a visual cross-check. The CAD views use simplified hardware
drawn in [references.py](src/references.py). The desk scenes are renders.
The illuminated keys show an example control page with sample readings.
Your configuration determines what appears on the Deck.
No manufacturer models or fonts are bundled. See the project
[license](../LICENSE) and [credits](../NOTICE).
