# Assemble the V3 PoE stand

![Labeled exploded view of the Deck, printed parts, USB lead, board and two screw sets](images/stack.jpg)

[Open the full-size drawing](images/stack.jpg). Numbers 01–05 match the
printed parts in the model files. The badge faces you here so you can
identify the lettering. Install it on the rear slope with both posts inside.

The V3 seat, badge retention, ports and carrier fit the test hardware.
The complete V3 build, long-term grip and thermal performance remain
unverified. [Print the samples first](Printing.md). Keep the stand
unpowered during all fit checks.

## Parts list

| Quantity | Part |
| --- | --- |
| 1 | Elgato Stream Deck MK.2 Scissor Keys, 15 keys, USB `0fd9:00a5` |
| 1 set | Waveshare ESP32-S3-POE-ETH-M with headers and PoE Module (B) |
| 1 each | Active IEEE 802.3af port and Ethernet patch cable |
| 1 | Short USB-C to USB-C data lead with sideways board elbow |
| 4 | M3 × 8 mm pan heads for the carrier, no washers |
| 4 | M3 × 12 mm flat heads, 90° countersink, for the tray |
| 1 set | Shell, tray, flat carrier, tile and two sliding keepers |
| Optional | 12 mm feet thicker than the 0.5 mm recesses |

Have a matching screwdriver and a small flat tip for the keepers.
The PCB clips in without screws. Fit is specific to this combination.
The regular MK.2, other controllers and different plug bodies need their
own checks.

## Bench power check

Read [hardware and power](../docs/HARDWARE.md#waveshare-esp32-s3-poe-eth-m)
before connecting cables. Use [deckz-eth.yaml](../deckz-eth.yaml).
Leave the Wi-Fi board and its solder modification out of this build.

1. With RJ45 unplugged, use the PC cable for the
   [initial flash](../docs/BUILDING.md#waveshare-ethernet).
   **Never combine PoE with a PC or another USB power source.**
2. Disconnect USB-C. With power off, check module orientation and fit
   the PoE module. Test active 802.3af alone for DHCP and network logs.
   Disconnect Ethernet again before fitting parts.
3. Check board revision, power budget and voltage under load. The tested
   socket powered the Deck, but its fixed USB-C role and downstream
   current capacity limit what can be assumed about other combinations.

## Badge

![The removable tile above the beveled roof pocket and two through openings](images/badge.jpg)

Use the receiver, blank and **both** parts of `05_Keepers` from [plate 00](Printing.md#00_fit3mf). The receiver is cut from the production shell and has the same build direction. Place it on its side with the recessed face against the blank.

1. Clean the bevel, two through openings and recesses in the forks. Check that the little hooks on the tips are separate. Do not file away the hooks.
2. Push the blank straight into the pocket. Both heads should pass through freely. If it binds, look for a hanging bridge thread or a ridge at the bed-facing end before altering the bevel.
3. Hold the blank flush and look at the **inside**. The wider end of the central rib points toward the rear. Place the two forks flat on the lands between the guides. Their screwdriver slots face the Deck opening, which is the bed-facing edge of T2.
4. Slide each fork away from the build-plate edge, toward the wider end of the rib. The prongs ride under the flared head, then recover behind the post. Look for both tips on the far side of the post. The handle end must stay accessible.
5. Check the visible face at both ends. It should stay even in the recess when pressed at a corner or pulled gently. Retest on the full shell before installing electronics.

![The left keeper seated and the right one ready to slide, with the front edge nearest you](images/keepers.jpg)

Repeat on the empty shell with the final tile before installing the tray.
Orange highlights the forks in the render. If one slips, check that both
tips have crossed the post. Never bend the upright posts.

## Board and cable

![Carrier with locating pegs and free clip arms](images/carrier.jpg)

The two antenna-end pegs enter clear holes. Support the PCB on the posts
and black header spacers. The metal pins must carry no load.

![Clip ledges above the board edge](images/clip.jpg)

Make sure the hooks clear the solder joints on your board revision.
The renders simplify the electronic components.

The following cable dimensions are CAD allowances. The default route
uses a 22.8 × 15.4 × 6.3 mm board elbow turning left as seen from behind.
Its overmould has only 0.05 mm nominal panel clearance. The return is
20 × 13.2 mm. Allow about 119.4 mm of flexible lead between angled plugs
**plus assembly slack** for a 3.8 mm cable at 15 mm modeled minimum
bend radius. Check your cable's actual bend limit and strain relief.

![USB-C tip aligned just to the left of the socket in the Deck recess](images/socket.jpg)

The Deck plug inserts **to the right viewed from behind**. The modeled
32.6 × 10.6 × 5.8 mm plug leaves about 0.50 mm above the recess floor.
Try the sideways insertion with the Deck outside the stand.

## Close the stand

![Orange USB lead through the return with the housing removed](images/edge-open.jpg)

1. Disconnect power, network and USB. Test the loose prints. Fit the
   [badge and both keepers](#badge) to the empty shell. The face stays on
   the outside and the clips go on from the Deck opening.
2. Place the carrier on a flat surface. With Ethernet on top, align the
   antenna holes and both pin rows. Lower the board straight down. Press
   only on clear board edges. Confirm all four hooks return above the PCB.
   Stop if the board bows, any pin bottoms or a hook presses on a solder
   joint.
3. Lower the loaded carrier into the tray about 4.4 mm forward of its seat.
   Slide it back to engage the openings. Fit four **M3 × 8 mm pan heads**
   through the slots. Use the ±1.4 mm adjustment and the actual plugs to
   align both sockets. Tighten lightly after checking.

   The screws project 5.2 mm into blind pilots 5.4 mm deep without washers.
   Check actual head and thread lengths. Shorten a bottoming screw before
   assembly. Do not drive through the sole.
4. Insert the smaller pigtail end lengthwise through the rounded return.
   Seat the external elbow into USB-C. Leave the other end free for the Deck.
5. Raise the tray through the underside and guide the cable out the open
   front. Keep it clear of the clips, vents and board. Fit four
   **M3 × 12 mm flat heads** into the 90° countersinks from below. Check
   that the heads sit below the surface. The four larger round pockets
   are for optional 12 mm feet. The feet must project beyond the 0.5 mm
   recesses.

   ![Four flat-head screws in the corners of the tray and four empty foot recesses](images/underside.jpg)

6. Connect the Deck from the side while it is outside the opening. Feed
   the slack back and press the case straight home. Check the shoulder,
   plugs, LED window and sole. Apply PoE only after inspection. Check for
   excessive heat, movement or softened parts on the first assembled run.

## Service and troubleshooting

To service the assembly, remove power and pull the Deck straight out while supporting its cable. Release the badge clips through the opening. For the board, remove the tray, undo the carrier screws and slide the carrier forward before lifting. Ease each pair of side tabs outward just enough to clear the PCB. A thin plastic strip can hold a released pair clear. Lift the board straight up off the pegs and pins.

For badge removal, support the tile from outside. Pull each keeper by
its slot about 11 mm toward the Deck opening, parallel to the roof.
Lift it clear and push the posts from inside. Avoid the PCB and the
visible bevel. Carry the stand by its base, since friction holds the Deck.

If the Deck stays dark, disconnect power and check both plug shoulders,
the data cable and USB role guidance. Never add a second supply.
For serial recovery remove Ethernet and the Deck before connecting a PC.
