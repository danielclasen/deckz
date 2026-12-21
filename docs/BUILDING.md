# Build and install

Use Python 3.12 and ESPHome 2026.12.2 for the tested build. The board
profile selects ESP-IDF 5.5.6. Allow disk space and internet access for
the first toolchain and component downloads.

```sh
git clone https://github.com/danielclasen/deckz.git
cd deckz
python3.12 -m venv .venv
. .venv/bin/activate
python -m pip install esphome==2026.12.2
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
Identify the board by its USB serial ID. Back up existing firmware before
writing. These examples use esptool 5 and a 16 MB board.

```sh
esphome config deckz-eth.yaml
esphome compile deckz-eth.yaml
PORT=/dev/ttyACM0  # replace with the verified serial device
esptool --chip esp32s3 --port "$PORT" read-flash 0 0x1000000 original.bin
esptool --chip esp32s3 --port "$PORT" verify-flash 0 original.bin
IMAGE=.esphome/build/deckz-eth/build/firmware.factory.bin
esptool --chip esp32s3 --port "$PORT" --after no-reset write-flash 0 "$IMAGE"
esptool --chip esp32s3 --port "$PORT" --after no-reset verify-flash 0 "$IMAGE"
```

Check that each command succeeded before continuing. Use a fresh backup
filename for every board. ESPHome versions with different build layouts
print the factory image path at the end of compilation. Use the complete
factory image for the initial flash. The device stays in download mode
until power is removed.

**Unplug USB-C before connecting the PoE cable.** Allow time for DHCP.
Open `http://deckz-eth.local/` or use the lease address. Verify logs over
the encrypted native API. Later updates use Ethernet OTA.

```sh
esphome logs deckz-eth.yaml --device deckz-eth.local
esphome run deckz-eth.yaml --device deckz-eth.local
```

The example hostnames depend on mDNS. Substitute the current IP on routed
networks. The API uses TCP 6053 and ESPHome OTA uses TCP 3232.

## ESPHome Device Builder

Copy these paths into the Device Builder configuration directory,
preserving relative locations.

* Your entry file and `packages/bridge.yaml`
* `boards/s3-n16r8.yaml` for both profiles
* `boards/waveshare-s3-eth.yaml` for Ethernet
* `components/deck_bridge/` including `__init__.py`

Merge the required keys for the selected entry into the existing secrets file.
Reuse existing Wi-Fi entries when they match. Never overwrite unrelated
secrets. Validate the deckz entry, then install via serial or use wireless
installation if the same node is already provisioned with the OTA password.
Device Builder manages firmware. The Ethernet configuration enables the
encrypted native API for network logs. The Wi-Fi example omits the API.

## Checks without hardware

```sh
tools/check native
tools/check config
tools/check compile
tools/check config deckz-eth.yaml
tools/check compile deckz-eth.yaml
```

Native tests use a C11 and C++17 compiler. The other checks need ESPHome
on PATH and generate disposable credentials in a temporary directory.
The config checks verify the expanded network selection, USB settings,
key count and W5500 wiring. They never flash a device. CI builds both
profiles and publishes no binaries.

## Hardware smoke test

Use harmless test actions. Check all 15 numbered tiles, physical press
and release, and a simulated tap. Verify a single webhook per press and
both MQTT edges. Reset USB and check that attachments and delivered
images increase. Test a cable reconnect while a key is held and ensure
the release reaches the receiver. Link Companion, change pages, restart
the server and watch for reconnection. Clear the host to restore standalone
mode. Verify OTA and persisted settings. Record board revision, versions
and results without identifiers or logs containing credentials.
