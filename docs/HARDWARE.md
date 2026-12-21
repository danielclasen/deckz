# Hardware and power

## Dual USB-C Wi-Fi board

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

### What changed on the prototype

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

### Before reproducing this setup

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

## Waveshare ESP32-S3-POE-ETH-M

The [Waveshare product page](https://www.waveshare.com/esp32-s3-eth.htm)
identifies the -M kit as the ETH board with pre-soldered headers and a
PoE module. The [board wiki](https://www.waveshare.com/wiki/ESP32-S3-ETH)
describes the W5500 and IEEE 802.3af power option. Use
`deckz-eth.yaml` for wired DHCP. The controller has 16 MB flash and 8 MB
octal PSRAM.

| Function | GPIO |
| --- | --- |
| W5500 reset, active low | 9 |
| W5500 interrupt, active low | 10 |
| SPI MOSI / MISO | 11 / 12 |
| SPI clock / chip select | 13 / 14 |
| Native USB D− / D+ | 19 / 20 |
| UART0 TX / RX on the headers | 43 / 44 |

### One USB-C port, two roles

| Phase | RJ45 | USB-C |
| --- | --- | --- |
| First flash or serial recovery | Unplugged | PC with a data cable |
| Network check | Active 802.3af PoE | Unplugged |
| Normal use and Ethernet OTA | Active 802.3af PoE | Stream Deck with a data cable |

**Never apply PoE while a PC or another source is connected to USB-C.**
The [Waveshare schematic](https://files.waveshare.com/wiki/ESP32-S3-ETH/ESP32-S3-ETH-Schematic.pdf)
shows USB VCC and POE_5V on the same side of D1. That diode does not
isolate the two sources. The Type-C connector has 5.1 kΩ pull-downs on
CC1 and CC2. These advertise a sink. Host firmware can drive the USB data
pair but cannot change the fixed CC resistors. This is not a general
purpose USB-C power source.

1. With the Ethernet cable unplugged, use USB-C for the
   [initial flash](BUILDING.md#waveshare-ethernet).
2. Disconnect USB-C entirely. Fit the PoE module with power disconnected
   and check its orientation. Connect the board's RJ45 jack to an active
   IEEE 802.3af port. Verify DHCP and network logs before attaching the Deck.
3. Check your PCB revision and the power budget, including the Deck,
   board and cable losses. Verify the USB voltage under load. A dark
   peripheral or missing enumeration may indicate a Type-C role issue.
   Stop if the supply is unstable. Do not copy the other board's solder
   modification or inject power from another USB source.
4. For serial recovery unplug PoE and the Deck first. Hold BOOT while
   connecting USB-C to the PC, then release BOOT to enter download mode.

The firmware uses UART0 and encrypted network logs. When the application
takes over the native port the USB serial device may disappear. A logical
USB reset cannot physically interrupt a fixed VBUS connection.

### Verification status

The following checks passed on one ESP32-S3-POE-ETH-M with its PoE
module, an MK.2 Scissor, ESPHome 2026.12.2 and Companion 5.1.5.

| Check | Observed result |
| --- | --- |
| Power and networking | One Ethernet cable powered the board and provided a DHCP lease. No solder changes were needed. |
| USB host | The unmodified USB-C socket powered and enumerated the Deck with a direct data cable. |
| Companion Satellite | All 15 key images arrived. Two physical key presses changed pages in both directions. |
| USB recovery | **Reset USB** reattached the Deck and restored the cached images without a cable change. |
| Management | Encrypted native API logs and an Ethernet OTA update worked with the Deck connected. |
| Reboot | After **Restart bridge**, USB and Companion reconnected and all 15 images arrived again. |

The test did not measure downstream voltage under load, current limiting
or performance with other cable and PCB revisions. USB-C compliance
and downstream current capacity remain unverified.
