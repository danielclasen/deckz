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

Edit the ignored `secrets.yaml`. Replace every placeholder. Generate
three independent passwords for setup, web and OTA, for example by running
`python -c 'import secrets; print(secrets.token_urlsafe(24))'` three times.
Keep the OTA password for future updates. Keep the build directory private
because firmware includes credentials.

## First install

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

## ESPHome Device Builder

Copy these paths into the Device Builder configuration directory,
preserving relative locations.

* `deckz.yaml` and `packages/bridge.yaml`
* `boards/s3-n16r8.yaml`
* `components/deck_bridge/` including `__init__.py`

Merge the five keys from the example into the existing secrets file.
Reuse existing Wi-Fi entries when they match. Never overwrite unrelated
secrets. Validate the deckz entry, then install via serial or use wireless
installation if the same node is already provisioned with the OTA password.
Device Builder manages firmware. This configuration does not enable the
Home Assistant native API.

## Checks without hardware

```sh
tools/check native
tools/check config
tools/check compile
```

Native tests use a C11 and C++17 compiler. The other checks need ESPHome
on PATH and generate disposable credentials in a temporary directory.
They never flash a device. CI runs all three and publishes no binaries.

## Hardware smoke test

Use harmless test actions. Check all 15 numbered tiles, physical press
and release, and a simulated tap. Verify a single webhook per press and
both MQTT edges. Reset USB and check that attachments and delivered
images increase. Test a cable reconnect while a key is held and ensure
the release reaches the receiver. Link Companion, change pages, restart
the server and watch for reconnection. Clear the host to restore standalone
mode. Verify OTA and persisted settings. Record board revision, versions
and results without identifiers or logs containing credentials.
