# Architecture

```text
Stream Deck <-> USB worker <-> key snapshots -> ESPHome loop
                     ^                             |
                     |                             v
                JPEG cache <--- renderer <--- network worker <-> Companion
                                                   |        <-> MQTT
                                                   +--------> HTTP queue
```

## Component boundaries

* `deckz.yaml` selects Wi-Fi and `deckz-eth.yaml` selects the Waveshare
  W5500 profile. Both use the same S3 memory and USB settings. The
  Ethernet profile uses an interrupt pin and a 20 MHz SPI clock. Network
  diagnostics live in the entry files. Both share `packages/bridge.yaml`.
  The Python entry point in `components/deck_bridge` requests ESP-IDF
  components and the Espressif JPEG encoder.
* `deck_usb.cpp` owns the USB client, transfers and reattachment.
  A daemon services library events. The USB worker queues key snapshots.
  The ESPHome loop compares snapshots and queues changed edges. Detach
  releases held keys. A transfer failure requests a root port reset.
  If teardown cannot complete safely the controller restarts.
* `deck_bridge.cpp` routes events to Companion or standalone actions.
  Satellite key indices are zero-based. Web labels, MQTT topics and POST
  bodies use one-based numbers. Slot 15 stores Companion and 16 stores
  MQTT. Network state comes from ESPHome's network component.
* `satellite.h` handles line parsing and the 5 × 3 registration. The
  client replies to PING and sends keepalives. A reconnect starts a
  fresh registration. If the device is still unregistered after six
  seconds, the bridge closes the socket and retries after four seconds.
  This covers rapid reboots where the previous session still owns the
  device ID and the new socket receives keepalives without an acknowledgement.
  Incoming bitmaps are base64 RGB, 72 × 72 pixels.
* `render.cpp` draws labels or decodes RGB, rotates 180 degrees and
  encodes JPEG. A mutex protects 15 cached images of up to 16 KiB each
  in PSRAM. The worker snapshots one image for transmission. Dirty flags
  suppress identical updates and are restored on attach.
* Queue capacity is finite. Network outages, stalled receivers and heavy
  bursts can drop events. HTTP has its own worker. Do not rely on the
  bridge for safety-critical actions.

## Satellite PIN entry

The bridge advertises `PINCODE_LOCK=FULL` in `ADD-DEVICE`. Companion
owns the PIN and the lock policy. A matching `LOCKED-STATE` supplies
the lock flag, masked character count and optional surface rotation.
The same mapping drives the local keypad renderer and input handling.
The network worker redraws the status tile when only the count changes.
Ordinary page updates cannot overwrite the keypad while locked.

Only a physical digit down sends a `PINCODE-KEY` message. Releases,
synthetic taps and unused tiles send nothing while locked. Screen
changes invalidate queued events, and a release is sent to the normal
page only for a press forwarded to that page. Unlock clears the keypad
cache before Companion repaints the page. A new connection starts with
fresh protocol state. The firmware does not log USB key masks or assemble
the PIN. Satellite traffic itself is unencrypted.

## USB compatibility

The Scissor Deck advertises unusually large interrupt endpoints.
Only after matching `0fd9:00a5`, `prepare_pipes` validates the HID
interface and endpoints before adjusting the host's in-memory OUT
descriptor to 64 bytes. The device firmware is unchanged. The USB host
splits each 1024-byte report into packets. Eight header bytes describe
the key, final flag, payload length and page index. The last report is
zero padded. IN uses up to 512 bytes and requires the profile's receive
buffer bias. This depends on ESP-IDF internals. Retest on SDK upgrades.

## Adding hardware

1. Add a profile under `boards/` for the controller, memory, UART,
   SDK options and any board-specific USB power control. Keep the
   existing profile working.
2. Add a top-level entry file composing that profile with
   `packages/bridge.yaml` and the appropriate network configuration.
   An Ethernet entry should omit Wi-Fi and captive portal settings.
3. Extend the isolated build check and CI to compile the new entry.
   Document pin use, power source and isolation, then complete the
   [hardware smoke test](BUILDING.md#hardware-smoke-test).
4. List verified combinations separately from proposed hardware.
   Supporting another Deck model also requires its own descriptor and
   report tests. Never broaden the USB workaround by vendor alone.
