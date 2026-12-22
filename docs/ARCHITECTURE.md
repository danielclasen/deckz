# Architecture

```text
Stream Deck <-> USB worker -> key snapshots -> network worker <-> Companion
                     ^                             |        <-> MQTT
                     |                             +--------> HTTP queue
                JPEG cache <--- render worker <--- frame pool
```

## Component boundaries

ESPHome copies source files directly inside this external component.
Keep the C++ sources and headers together under `components/deck_bridge/`.
Moving a header into a subdirectory leaves it out of both generated
builds. The separate `deckz_webp/` directory works because the component
registers it explicitly with ESP-IDF.

During setup, `Startup` keeps each new task waiting for its first
notification. The USB host starts with its root port disabled. Once the
queues, encoders, image pool, transfers and client are ready, setup
enables the root port and releases the tasks. If a step fails, the
component rolls back the waiting tasks and reports failure to ESPHome.
This controls USB enumeration. Physical VBUS power depends on the board.

* `deckz.yaml` selects Wi-Fi and `deckz-eth.yaml` selects the Waveshare
  W5500 profile. Both use the same S3 memory and USB settings. The
  Ethernet profile uses an interrupt pin and a 20 MHz SPI clock. Network
  diagnostics live in the entry files. Both share `packages/bridge.yaml`.
* `deck_usb.cpp` owns USB transfers and reattachment. The USB worker
  timestamps snapshots and wakes the network task. It sends a 32-byte
  Gen 2 brightness feature report over the control endpoint and retries
  failed commands separately. Detach releases held keys. A failed
  interrupt transfer requests a root port reset. If teardown cannot
  complete safely, the controller restarts.
* `deck_bridge.cpp` routes changes in key masks. An ESPHome tap queues
  one event and the worker emits both edges. A bounded read loop
  checks for input between chunks, yields under load and waits on
  notifications when idle. HTTP has its own queue. Check **Input drops**
  after bursts. Do not rely on the bridge for safety-critical actions.
* Companion key indices are zero-based. Web labels, MQTT topics and POST
  bodies use one-based numbers. The shared YAML calls named settings on
  `DeckBridge`. A successful `tap` or `navigate` queues a command for the
  network worker. Locks, held physical keys and session changes can still
  block the action.
* `standalone.cpp` interprets saved labels and webhook URLs, handles MQTT
  and posts HTTP actions. The network worker reserves all input for a
  configured Companion host, including during an outage. A session number
  discards old queued taps and webhook requests when routing changes.
* `image.h` defines image sizes, formats and rotation. `pinpad.h` shares
  one keypad layout between physical input and rendering. The codecs
  and renderer can work independently of the Satellite parser.
* `transport.cpp` supports IPv4 TCP with TCP_NODELAY and a WebSocket
  client with a 128 KiB PSRAM receive ring. `framing.h` joins fragmented
  lines, with a limit of 25,600 bytes. Overflow closes the session.
* `satellite.h` registers a simple 5 × 3 grid. It waits for `CAPS` on
  API 1.10+, negotiates compressed formats on 1.12+ and defaults to
  RGB for legacy peers. It replies to PING and sends keepalives. After
  six seconds without registration, it closes the socket and retries
  four seconds later. The previous session may still own the device ID
  after a fast reboot. PONG traffic cannot extend the registration timer.
* The surface follows USB presence unless virtual mode is enabled. A
  three-second grace period accommodates short root port resets.
  Intentional disconnects send `REMOVE-DEVICE` before socket closure.
  Losing the link replaces stale controls with an offline screen.

## Idle display

The network task owns `IdleDisplay` in `idle.h`. Companion supplies the
per-surface settings through `CONFIG_FIELDS` and `DEVICE-CONFIG`.
The task checks elapsed time against a monotonic 64-bit clock. It
interpolates brightness without blocking input or waiting for USB.
The last settings stay in effect during a transport outage. USB
reattachment or switching to a different Companion host starts fresh.

Physical snapshots pass through the wake filter before normal key and
PIN routing. A visible key forwards both edges. At zero sleep brightness
the filter can consume a whole chord until every key is released. Remote
taps bypass the physical timer. The USB worker draws a single cached
black JPEG over all keys during blackout. It continues to accept updated
artwork into the ordinary slots and marks all keys for redraw on wake.

## Rendering and bitmap IDs

`frames.h` describes a fixed pool of 88 PSRAM slots. A slot holds up to
24 KiB of wire data, a 16 KiB JPEG and metadata. Exact byte equality
allows reuse before decoding. The latest pending image for each key
wins. The separate render task pins a slot while it decodes, rotates
180 degrees and encodes a JPEG. The USB worker snapshots one image for
transmission. It suppresses identical updates and restores all cached
images when a Deck attaches.

`KEYS-CLEAR` cancels previous assignments immediately. For 50 ms a new
key assignment can replace a pending blank. The remaining blanks
flush even if no more data arrives. Lock transitions and disconnects
cancel this window. A render completing after cancellation cannot paint
a new screen. The cache keeps no images across sessions or restarts.

The optional [bitmap cache preview](USAGE.md#image-formats-and-caching)
uses Companion's connection-wide dictionary. With API 1.16+, the
advertised flag and explicit opt-in, the client sends `BITMAP-CACHE`
before `ADD-DEVICE`. It waits for the matching budget acknowledgement
before accepting IDs. Companion initially charges 72 × 72 × 4 bytes per
bitmap. The advertised budget allows 71 such provisional entries.
Fifteen further slots cover queued keys, one covers a running render and
one accepts a replacement. Memory is preallocated even with preview off.

A full bitmap plus `BITMAP_ID` pins a slot. The bridge sends
`BITMAP-COST` with the slot's actual size. About 35 full slots fit
at that cost. References reuse the same data or finished JPEG.
`BITMAP-EVICT` releases the specified IDs or all IDs. Local reuse of
identical bytes remains possible. Late images on a locked surface can
populate the dictionary without reaching USB. A reference miss forces
a fresh, uncached connection. Decoder failure also requests RGB.
New settings or a restart retry the preferred mode.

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
