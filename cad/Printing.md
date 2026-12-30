# Print and check the V3 stand

[Build the three plates](README.md#build-the-plates) or open the matching
V3 3MFs. Check the [hardware list](Assembly.md) first. Use millimetres,
100% scale and the supplied rotations. Disable auto-orientation and
auto-arrange. Choose your own machine and filament presets.
Teal marks the carrier and orange marks the keepers in the plate
renders. The first two plates can each print in one color.

## Reference slice

The original diagnostic run used OrcaSlicer 2.5.4, an X1 Carbon with
AMS, PLA and a 0.6 mm nozzle. These settings are a starting point.
The files carry geometry and part assignments only.

| Setting | Value |
| --- | --- |
| First layer / later layers | 0.30 / 0.18 mm |
| First layer and wall widths | 0.62 mm |
| Walls | Arachne, two, inner then outer |
| Bottom shell / seam | Three layers / aligned |
| Infill | 15% grid |
| XY contour / hole compensation | Both zero |
| Elephant foot compensation | 0.15 mm on layer one |
| Supports / brim | Both off |

## 00_Fit.3mf

![Bed viewed from above with the front at bottom](images/fitmap.jpg)

With the front of the bed nearest you, find the seat at lower left,
carrier at lower right and forks at upper right. Use disconnected hardware.

1. **T1 seat, face down.** Check two continuous paths at both ends of all
   eight 1.16 mm webs in preview. Clear strings from the relief slots.
   Remove tape from the Deck. Put the bed face against the underside of
   the faceplate, thicker return at the bottom. Press evenly and check
   the 113.35 × 79.70 mm opening for rocking and an even pull. Stop for
   whitening, bowing or a high corner. Check first-layer spread before
   adjusting grip. Repeat on the empty shell, which is stiffer.
2. **T2 receiver, narrow end down.** Check both windows, then try the
   face-down blank and both flat forks using the [badge steps](Assembly.md#badge).
   The blank can be your finished single-color tile.
3. **T3 ports, rear down.** Check the strip under the return, both plugs
   together, the Ethernet latch and the full LED window. Try threading
   the smaller plug through the rounded opening.
4. **04 carrier, straps down.** Confirm the four arms move independently.
   Try the [board fit](Assembly.md#board-and-cable). Inspect the 0.95 mm
   channel ends and 1.24 mm middle if the pin rows rub. Never bend pins.
5. **Optional T4** is separate in `rebuilt/print/STL/T4_Pilots.stl`.
   Print flat with blind holes up. From the notched corner try 2.50,
   2.60 and 2.70 mm with your M3 screws. The design uses 2.60 mm.
   If necessary change `pilot3` in a settings copy and rebuild the set.

## 01_Body.3mf

![Shell on its seat, tray on its back, carrier and forks flat](images/bodymap.jpg)

Remove **04 and 05** from this plate if reusing the carrier and both
keepers from 00. Keep 01 Monocoque seat down and 03 Chassis rear panel
down. Check the spring paths again. Leave the recessed ties across the
five longest vents on each side intact. Inspect the short bridges above
the badge windows. Dry-fit the Deck before adding electronics.

## 02_Badge_AMS.3mf

![One tile shown posts up for printing and flipped to show the finished lettering](images/ams.jpg)

Keep one object with two registered parts. Assign black to the body
and white to the wordmark. The visible face goes down, posts up.
The artwork is already mirrored. Do not realign the letters or drop
them separately. The selected four white layers fill **0.84 mm**
(0.30 + 3 × 0.18). Check both colors on layers 1–4 and black only
from layer 5 onward. Check purge and prime tower placement. Different
heights can change the layer count. [Install the tile](Assembly.md#badge).

## Custom badge

Keep the [blank](custom/Custom_Blank.step) at Z = 0 on its visible face.
Preserve the bevel, fillets and both posts. Center art within 50 × 8.5 mm,
mirror once across YZ and cut 0.84 mm, retaining the positive as the
second body. Alternatively use the active CAD environment and your own
licensed bold font or closed planar DXF outlines with nested counters.

```sh
python src/custom_badge.py --label LIVE --font Bold.ttf --out rebuilt/live
python src/custom_badge.py --dxf mark.dxf --out rebuilt/mark
```

Inspect fine features in the slicer and test the new tile on T2.
