# Build and install

Install the ESPHome version in [requirements.txt](../requirements.txt)
using the Python version in [CI](../.github/workflows/ci.yml).
The [board profile](../boards/s3-n16r8.yaml) selects ESP-IDF.
Allow disk space and internet access for the first toolchain and
component downloads. The build downloads the portable libwebp
decoder sources from the WebM Project release
bucket and checks the archive against the SHA-256 in the component's
CMake file. ESP-IDF resolves libpng, the JPEG encoder and WebSocket
client through its component manager.

```sh
git clone https://github.com/danielclasen/deckz.git
cd deckz
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
cp -n secrets.example.yaml secrets.yaml
```

Edit the ignored `secrets.yaml`. Use the keys for your selected profile.

| Entry | Required secrets |
| --- | --- |
| `deckz.yaml` | `wifi_ssid`, `wifi_password`, `deckz_setup_password`, `deckz_web_password`, `deckz_ota_password` |
| `deckz-eth.yaml` | `deckz_web_password`, `deckz_ota_password`, `deckz_eth_api_key` |

Generate independent passwords with `openssl rand -hex 16` and the
Ethernet API key with `openssl rand -base64 32`. Store each output as a
quoted YAML string. Keep the OTA password and API key for future updates.
Build directories contain credentials. For independent deployments, use
separate secret files or unique secret names in local copies of the package.

## Dual USB-C Wi-Fi

The Wi-Fi entry uses `power_save_mode: none` to reduce delays on
small updates. This can increase power consumption. Check your power
budget and wiring first. To use the ESPHome light power saving setting
instead, set `power_save_mode: light` under `wifi:`.

Read [Hardware](HARDWARE.md). Disconnect the Deck, connect a USB data cable
to **COM** and identify its serial port. Substitute that port below.

```sh
esphome config deckz.yaml
esphome run deckz.yaml --device /dev/ttyUSB0
```

If automatic download mode fails, hold BOOT, tap RST and release BOOT
before retrying. Exit logs with Ctrl-C. Verify the power arrangement
before connecting the Deck. For later Wi-Fi updates use
`esphome run deckz.yaml --device deckz.local` or the assigned IP.
An update interrupts controls. Retain serial access for recovery.

## Waveshare Ethernet

Read [Waveshare wiring](HARDWARE.md#waveshare-esp32-s3-poe-eth-m) first.
Connect only USB-C to the PC. Leave the Ethernet cable and Deck unplugged.
Identify the board by its USB serial ID. These examples use esptool 5
and a 16 MB board. Build the image first.

```sh
esphome config deckz-eth.yaml
esphome compile deckz-eth.yaml
```

Check the factory image path in the successful build output. Replace
`PORT` below with the verified device. The block creates a private
backup directory outside the checkout and stops on a failed command.
Keep the backup secure. It can contain credentials.

```sh
(
  set -eu
  umask 077
  PORT=/dev/ttyACM0
  IMAGE=.esphome/build/deckz-eth/build/firmware.factory.bin
  test -s "$IMAGE"
  BACKUP=$(mktemp -d "$HOME/deckz-backup.XXXXXXXX")/original.bin
  printf 'Backup location: %s\n' "$BACKUP"
  esptool --chip esp32s3 --port "$PORT" read-flash 0 0x1000000 "$BACKUP"
  esptool --chip esp32s3 --port "$PORT" verify-flash 0 "$BACKUP"
  esptool --chip esp32s3 --port "$PORT" --after no-reset write-flash 0 "$IMAGE"
  esptool --chip esp32s3 --port "$PORT" --after no-reset verify-flash 0 "$IMAGE"
)
```

Confirm the final verification succeeded. The board stays in download
mode until power is removed. If you need to repeat the procedure, see
[serial recovery](HARDWARE.md#one-usb-c-port-two-roles).

**Unplug USB-C before connecting the PoE cable.** Allow time for DHCP.
Open `http://deckz-eth.local/` or use the lease address. Verify logs over
the encrypted native API, then stop the log stream with Ctrl-C.

```sh
esphome logs deckz-eth.yaml --device deckz-eth.local
```

After checking power, plug the Deck into USB-C and follow the
[first connection checks](USAGE.md#first-connection). Leave the Deck
connected for later Ethernet OTA updates. Each update restarts the
bridge and briefly interrupts controls.

```sh
esphome run deckz-eth.yaml --device deckz-eth.local
```

The example hostnames depend on mDNS. Substitute the current IP on routed
networks. The API uses TCP 6053 and ESPHome OTA uses TCP 3232.

## ESPHome Device Builder

Copy these paths into the Device Builder configuration directory,
preserving relative locations.

* Your entry file and the whole `packages/` directory, including
  `bridge.yaml` and `version.yaml`
* `boards/s3-n16r8.yaml` for both profiles
* `boards/waveshare-s3-eth.yaml` for Ethernet
* The entire `components/deck_bridge/` directory, including
  `__init__.py`, `deckz_webp/CMakeLists.txt` and `deckz_webp/psram.h`

Merge the required keys for the selected entry into the existing secrets file.
Reuse existing Wi-Fi entries when they match. Never overwrite unrelated
secrets. Validate the deckz entry. For a new Waveshare use the
[first flash procedure](#waveshare-ethernet) above. For an existing
node, keep the same name, OTA password and API key. The **Wirelessly**
choice in Device Builder uses the network, including wired Ethernet.
Use it for logs and later updates. The Ethernet profile enables the
encrypted native API for logs. The Wi-Fi example omits the API.

If both boards share a Device Builder installation, give each board
its own web and OTA passwords. For example, put the Ethernet copies of
`boards/`, `packages/` and `components/` under `deckz-eth/`. Keep
`deckz-eth.yaml` at the top level, prefix its two include paths with
`deckz-eth/` and change the local component path in its copy of
`packages/bridge.yaml` to `deckz-eth/components`. Update the two
password references in that copy to match the Ethernet secrets.

## Checks without hardware

```sh
tools/check native
tools/check config
tools/check compile
tools/check config deckz-eth.yaml
tools/check compile deckz-eth.yaml
```

Native and compile checks use a C11 and C++17 compiler, pkg-config, libpng and libwebp
development headers. They simulate the idle clock, brightness ramps and
all physical key combinations on a dimmed or sleeping display.
On Debian or Ubuntu, install the dependencies with
`sudo apt-get install build-essential pkg-config libpng-dev libwebp-dev`.
The config and compile checks need ESPHome
on PATH and generate disposable credentials in a temporary directory.
The config checks verify the expanded network selection, USB settings,
key bindings, project version and W5500 wiring. After each firmware build,
the host compiles the worker tests with the same ArduinoJson and mbedTLS
sources. The tests drive the real bridge code with a simulated clock,
USB transfers, JPEG encoder and network I/O. They exercise disconnects,
page changes, locking, sleep and input routing without any live services.
These checks never flash a device. CI builds both profiles and publishes
no binaries. See [Maintaining deckz](MAINTENANCE.md) for release checks.

## Satellite preview test

Use the Node.js version from CI and a separate checkout of Companion. The
test checks the SHA-256 of four upstream TypeScript files before
loading them. It runs Companion's actual protocol codec, cache, image
ID calculation and bitmap selection against the C++ protocol peer.
It substitutes synthetic image data and uses standard input and output.
It needs no running server. The native codec tests cover pixel fidelity.

```sh
git clone --filter=blob:none --no-checkout https://github.com/bitfocus/companion.git ../companion-test
ref=$(awk '/repository: bitfocus\/companion/ {getline; print $2}' .github/workflows/ci.yml)
git -C ../companion-test checkout --detach "$ref"
tools/check preview ../companion-test
```

When updating the checkout, review `satellite-protocol/assets/satellite-api-features.json`
and the wire format at that revision before refreshing test hashes.
Keep upstream source out of the firmware and repository.

## Hardware smoke test

Use harmless test actions. Check all 15 numbered tiles, physical press
and release, and a simulated tap. Verify a single webhook per press and
both MQTT edges. Reset USB and check that attachments and delivered
images increase. Test a cable reconnect while a key is held and ensure
the release reaches the receiver. Link Companion, change pages, restart
the server and watch for reconnection. Clear the host to restore standalone
mode. Verify OTA and persisted settings. Record board revision, versions
and results without identifiers or logs containing credentials.

For PIN testing use a temporary Companion PIN on a trusted network.
Lock the surface and verify the [keypad layout](USAGE.md#companion-pin-lock).
Check masked feedback, then finish the PIN on the physical Deck. Verify
the original page returns without a button action on release. Reconnect
while locked and confirm the keypad returns. Keep test digits out of
screenshots, logs and fixtures.

Check 0%, midrange and restored brightness, including across a USB
reset. With no Deck attached, verify both default removal and the
virtual surface option. Disconnect the server and check the offline
tile. Use a test surface with no real actions to compare the
[image formats](USAGE.md#image-formats-and-caching) and confirm that
the preview stays inactive on Companion 5.1.5. On a compatible
development listener, return to a previous page and verify ID hits,
eviction under load, reconnect recovery and lock-screen precedence.

To check [idle dimming](USAGE.md#idle-dimming-and-sleep), use a harmless
page navigation key. With the defaults, verify **Dimmed** and 15%
after two idle minutes. The first press should change pages and wake
the display. Hold a key beyond the timeout and check that the timer
starts on release. Allow five minutes from release for **Sleeping**
and 0%. Live feedback should continue arriving without lighting the
keys. The first tap should restore the latest page without changing it,
and the next should navigate. Repeat while locked and verify that waking
does not add a PIN dot. Try shorter timeouts and a nonzero sleep level,
then restore the original settings.
