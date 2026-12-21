# deckz

[![CI](https://github.com/danielclasen/deckz/actions/workflows/ci.yml/badge.svg)](https://github.com/danielclasen/deckz/actions/workflows/ci.yml)

Plug a Stream Deck into an ESP32-S3 and put it on Wi-Fi. The ESP32 hosts
USB, draws the keys and forwards presses. No computer needs to sit beside
the Deck.

* **Companion Satellite** displays a remote Bitfocus Companion layout and
  sends press and release events back to the server.
* **Standalone** runs without Companion. Set labels and HTTP actions in a
  browser, send MQTT labels or subscribe to button events.
* **ESPHome** provides OTA updates, local web controls, Wi-Fi setup and
  diagnostics. Cached images are redrawn after USB reconnects.

## Hardware first

The tested combination is a dual USB-C ESP32-S3 N16R8 and a 15-key Elgato
Stream Deck MK.2 Scissor (`0fd9:00a5`). Other USB product IDs are rejected.
The prototype needed a **rear USB-OTG solder bridge** to power the Deck.
After that modification the native port can supply power. **Keep it away
from PCs and other power sources.** Read the [hardware guide](docs/HARDWARE.md)
before wiring anything. Loaded voltage still needs independent verification.

## Get started

1. Clone this repository and follow [Building and flashing](docs/BUILDING.md).
   Use the **COM** port for the first install.
2. With the power path verified, connect the Deck to **USB** using a data
   cable. Open `http://deckz.local/` and check **USB connected**.
3. Set **Key 01** to `HELLO` or enter a **Companion host**. See
   [Using deckz](docs/USAGE.md) for examples and troubleshooting.

Keep deckz on a trusted network. Control traffic is unencrypted.
The [architecture](docs/ARCHITECTURE.md) explains the USB workaround and
how to add board profiles. Contributions follow [AGENTS.md](AGENTS.md).

## Credits and licensing

Inspired by Joe Angell’s [ESPDeck](https://github.com/jangellx/ESPDeck)
HomeKit bridge. Its sibling project [DeckKit](https://github.com/jangellx/DeckKit/blob/v1.5.0/components/deckkit_deck/StreamDeck.cpp#L688-L721)
provided the oversized USB endpoint workaround. Thanks also to Dean Camera’s
[python-elgato-streamdeck](https://github.com/abcminiuser/python-elgato-streamdeck)
for the protocol reference.

Original deckz source is licensed under [Apache 2.0](LICENSE).
See [NOTICE](NOTICE) and the [DeckKit MIT license](LICENSES/DeckKit-MIT.txt).
Build dependencies retain their own licenses, including
[ESPHome](https://github.com/esphome/esphome/blob/dev/LICENSE).
This repository distributes source only. Review all dependency terms,
including GPLv3 obligations for ESPHome C++, before distributing firmware.
