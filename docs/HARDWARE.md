# Hardware and power

| Part | Tested setup |
| --- | --- |
| Controller | Long dual USB-C ESP32-S3 development board, ESP32-S3-WROOM-1 N16R8, 16 MB flash, 8 MB octal PSRAM |
| Board identification | Sold as TZT-F04-03. Check the module, connector labels and PCB revision before relying on a listing. |
| Peripheral | Elgato Stream Deck MK.2 Scissor, 15 keys, USB VID:PID `0fd9:00a5` |
| COM | USB-to-UART bridge for initial flashing, UART0 logs and board power |
| USB | Native full-speed host to the Deck over a USB-C data cable, GPIO19 D− and GPIO20 D+ |
| Network | 2.4 GHz Wi-Fi |

The build uses the ESP32-S3-DevKitC-1 target. The
[Espressif reference board](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html)
has different connectors. Its schematic cannot establish jumper wiring on
this board. An ESP32-C3 cannot run this native USB host profile.

## What changed on the prototype

With COM powered and the Deck on USB, both the inline meter and the Deck
stayed dark. The two halves of the **USB-OTG** footprint on the underside
were joined with solder. This enabled downstream VBUS on the tested board.
The **IN-OUT** footprint beside the RGB LED on the component side was
left untouched. No GPIO wire links were required.

```text
Underside, USB connectors facing left (location sketch)

      +---------------------------------------------+
 COM  |                                             |
      |                      ESP32-S3               | antenna
 USB  |    [ •—• ] USB-OTG                          |
      +---------------------------------------------+

Component side, USB connectors facing right

      +---------------------------------------------+
      |                     RST   BOOT              | COM
      | module                     RGB              |
      |                           IN-OUT [ • • ]    | USB
      +---------------------------------------------+
```

**Treat USB as a powered output after the modification.** A solder link
can tie VBUS directly to the board supply. Connecting a second source
can backfeed the board or a computer. Never use that port for flashing,
a charger, a second host or a hub that feeds power upstream. Use COM
for service. A software USB reset cannot open a solder link.

## Before reproducing this setup

1. Unplug all cables. Verify the exact PCB revision and trace the
   unpowered jumper with a meter and the board schematic. Confirm the
   intended 5 V rail and native connector VBUS. Stop if uncertain.
   A matching label alone is insufficient.
2. Check that the supply, cable, board power path and current protection
   can handle the board plus the Deck. Budget the Deck's declared 500 mA
   in addition to the ESP32, with margin for startup and Wi-Fi peaks.
   A solder bridge adds no current limiting or USB-C role negotiation.
3. Only on a confirmed matching board, bridge the two rear USB-OTG pads
   with power removed. Inspect for stray solder and check for shorts to
   ground before applying power. Leave IN-OUT alone.
4. Use a single regulated, current-limited source via COM. Verify VBUS
   at the Deck with appropriate test equipment during startup, full
   display updates and Wi-Fi activity. Confirm the voltage stays within
   the device specifications. Stop for excessive drop, heating or resets.

An inline meter indicated about **4.4 V at 0.2 A** during one test.
Meter accuracy and cable drop were unresolved. The Deck subsequently
worked without the meter. Successful enumeration does not validate the
power path. Verify supply stability before unattended operation.

## Future boards

The Waveshare ESP32-S3-ETH-M with PoE HAT is a candidate only. Before
adding a profile, verify native USB routing, Ethernet pin conflicts,
VBUS switching, backfeed protection and the PoE converter's spare current
under simultaneous network and display load. Do not copy this solder
modification to another board. See [Adding hardware](ARCHITECTURE.md#adding-hardware).
