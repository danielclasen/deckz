# deckz

[![CI](https://github.com/danielclasen/deckz/actions/workflows/ci.yml/badge.svg)](https://github.com/danielclasen/deckz/actions/workflows/ci.yml)

Plug a Stream Deck into an ESP32-S3 and put it on Wi-Fi or Ethernet.
The ESP32 hosts USB, draws the keys and forwards presses. With the
Waveshare PoE module, one Ethernet cable brings power and data to the
desk. No computer needs to sit beside the Deck.

* **Companion Satellite** displays a remote Bitfocus Companion layout and
  sends press and release events back to the server. A locked surface
  shows a [numeric PIN keypad](docs/USAGE.md#companion-pin-lock).
* **Standalone** runs without Companion. Set labels and HTTP actions in a
  browser, send MQTT labels or subscribe to button events.
* **ESPHome** provides OTA updates, local web controls, networking and
  diagnostics. Cached images are redrawn after USB reconnects.

Companion 5.1.5 supports brightness, lock dimming, WebP or PNG images,
custom variables and the [surface settings](docs/USAGE.md#companion-controls).
By default, deckz [dims after two minutes and sleeps after five](docs/USAGE.md#idle-dimming-and-sleep)
without locking. Dimmed keys still run their actions on the first press.
On a black sleeping Deck, the first press only wakes the display.

Repeated artwork can reuse a JPEG locally. The separate
[bitmap ID preview](docs/USAGE.md#image-formats-and-caching) requires a
compatible development server and is off by default.
See the [on-device measurements](docs/PERFORMANCE.md) for network,
render and USB results.

## Hardware first

Both profiles target the 15-key Elgato Stream Deck MK.2 Scissor
(`0fd9:00a5`). Other USB product IDs are rejected.

| Tested board | Entry file | First connection |
| --- | --- | --- |
| [Dual USB-C ESP32-S3 N16R8](docs/HARDWARE.md#dual-usb-c-wi-fi-board) | [deckz.yaml](deckz.yaml) | [Flash via COM](docs/BUILDING.md#dual-usb-c-wi-fi), then use Wi-Fi |
| [Waveshare ESP32-S3-POE-ETH-M](docs/HARDWARE.md#waveshare-esp32-s3-poe-eth-m) | [deckz-eth.yaml](deckz-eth.yaml) | [Flash via USB-C](docs/BUILDING.md#waveshare-ethernet) with PoE disconnected, then use Ethernet |

**Check the [power and wiring guide](docs/HARDWARE.md) before connecting
hardware.** The dual-port prototype required a rear USB-OTG solder bridge.
Keep its modified USB port away from PCs. The Waveshare worked without
soldering. **Never connect its USB-C port to a PC while using PoE.**

## Print the V3 PoE stand

![V3 CAD render on a studio desk with 15 illuminated example controls](cad/images/night.jpg)

The V3 stand holds the MK.2 Scissor at 49.7°. The Waveshare
ESP32-S3-POE-ETH-M and PoE Module (B) sit flat under the keys.
A short USB-C lead loops back into the stand, leaving one Ethernet
cable to run across the desk. Use [the Ethernet build](deckz-eth.yaml).

Start with the [fit plate and print guide](cad/Printing.md), then
[assemble the stand](cad/Assembly.md). The seat, badge retainers,
ports and carrier passed sample prints. Full assembly and cooling
still need testing. See the [editable CAD](cad/README.md) or download
the [manufactured parts STEP](cad/step/deckz.step).

## Get started

Use a [tagged source release](https://github.com/danielclasen/deckz/releases)
when available. The `main` branch includes changes since the last tag.
Build locally with your own ESPHome secrets.

1. Follow [Building and flashing](docs/BUILDING.md) for your profile.
2. Open `http://deckz.local/` for Wi-Fi or `http://deckz-eth.local/` for
   Ethernet. Verify power and connect the Deck with a USB data cable.
   Check **USB connected**.
3. Set **Key 01** to `HELLO` or enter a **Companion host**. See
   [Using deckz](docs/USAGE.md) for controls and troubleshooting.

Keep deckz on a trusted network. Web and Satellite traffic is unencrypted.
The [architecture](docs/ARCHITECTURE.md) explains the USB workaround and
how to add board profiles. See [AGENTS.md](AGENTS.md) for contributions
and [Maintaining deckz](docs/MAINTENANCE.md) for dependency and release PRs.

## Credits and licensing

Inspired by Joe Angell’s [ESPDeck](https://github.com/jangellx/ESPDeck)
HomeKit bridge. Its sibling project [DeckKit](https://github.com/jangellx/DeckKit/blob/v1.5.0/components/deckkit_deck/StreamDeck.cpp#L688-L721)
provided the oversized USB endpoint workaround. Thanks also to Dean Camera’s
[python-elgato-streamdeck](https://github.com/abcminiuser/python-elgato-streamdeck)
for the protocol reference.

Original deckz source is licensed under [Apache 2.0](LICENSE).
See [NOTICE](NOTICE) and the [DeckKit MIT license](LICENSES/DeckKit-MIT.txt).
Build dependencies retain their own licenses, including
[ESPHome](https://github.com/esphome/esphome/blob/dev/LICENSE),
[libpng](https://github.com/pnggroup/libpng/blob/v1.6.59/LICENSE),
[libwebp](https://github.com/webmproject/libwebp/blob/v1.6.0/COPYING)
and its [patent grant](https://github.com/webmproject/libwebp/blob/v1.6.0/PATENTS).
The [Satellite preview test](docs/BUILDING.md#satellite-preview-test)
uses a separate checkout of [Companion](https://github.com/bitfocus/companion).

Firmware is distributed as source only. Review all dependency terms,
including GPLv3 obligations for ESPHome C++, before distributing firmware.
