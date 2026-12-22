# Using deckz

Use `http://deckz.local/` on Wi-Fi or `http://deckz-eth.local/` on
Ethernet. The DHCP address works if mDNS is unavailable. Log in as
`admin` with the web password.

The Wi-Fi profile starts **deckz Setup** after 30 seconds without Wi-Fi.
Join with the setup password and use the captive portal. The Ethernet
profile uses wired DHCP only. Check **Ethernet IP** and **Ethernet MAC**
in the web UI. For network logs use the matching encrypted API key in
Device Builder. The bridge keeps running without a connected API client.

## First connection

1. Follow the [wiring guide](HARDWARE.md) for your board. On the Waveshare,
   verify **Ethernet IP** with the USB-C port empty before adding the Deck.
2. Connect the Deck. Check that **USB connected** turns on and **USB
   attachments** increases. With a fresh standalone configuration, look
   for 15 numbered keys and an increasing **Images delivered** counter.
3. Before configuring MQTT or Companion, set **Key 01** to `HELLO` and
   press it. The key should highlight until released. On an existing
   Companion setup, test with a pair of page navigation buttons.
4. To check recovery, choose **Reset USB**. The Deck should reattach
   and redraw all 15 keys. **Restart bridge** reboots the controller
   and briefly drops the network link. Both counters reset on reboot.

## Standalone controls

Leave **Companion host** empty. Keys run left to right, top to bottom,
from **01** to **15**. An empty field draws the key number.

| Set Key 01 to | Result |
| --- | --- |
| `LIGHTS` | Show a label and highlight it while pressed |
| `LIGHTS\|http://controller.example/lights` | Also send a JSON POST on press |

Use up to ten display characters. Letters render uppercase, digits and
`- . +` are supported, and other characters render as spaces. The entire
field including the optional URL is limited to 180 characters. The POST
body for key 01 is `{"key":1,"pressed":true}`. Only plain HTTP is supported.
No redirect following or guaranteed delivery. **Tap 01** simulates both
edges and triggers the configured action. While a physical key is held,
the bridge ignores remote taps of that key. Changing modes discards
queued webhooks from the old session. A request already in flight can
still complete.

Set **MQTT host** to a broker hostname or IPv4 address. The client uses
anonymous TCP on port 1883. With the broker connected, a key publishes
`DOWN` and `UP` at QoS 1 to `deckz/key/1` through `deckz/key/15`.
Publish up to ten bytes to `deckz/label/1` to override the first label.
An empty payload clears the override. Overrides are in RAM and leave
the webhook intact. Changing brokers clears old overrides. Retained
broker messages may reapply on reconnect.
Separate brokers or topic changes are needed for independent decks.

```sh
mosquitto_sub -h broker.example -t 'deckz/key/+' -v
mosquitto_pub -h broker.example -t deckz/label/1 -m LIVE
```

## Companion Satellite

1. Enable the Satellite TCP service in Bitfocus Companion and allow
   inbound TCP 16622 from the bridge. Companion runs on a separate host.
2. Connect the Deck and set **Companion host** to the server hostname
   or IPv4 address. Confirm **USB connected** and **Companion linked**.
   A 5 × 3 surface with a `deckz-` ID appears under **Surfaces**.
3. Choose a page in Companion and change a harmless button. Confirm
   the key and **Images delivered** update. The bridge forwards both
   press and release. Existing page buttons keep working.

| Companion host | Listener |
| --- | --- |
| `companion.example.org` | Satellite TCP, port 16622 |
| `192.0.2.1:18022` or `tcp://192.0.2.1:18022` | Custom TCP port |
| `ws://companion.example.org` | Satellite WebSocket, port 16623 |
| `ws://companion.example.org:18023/path` | Custom WebSocket listener or proxy |

Use a trusted LAN. Both transports are unencrypted. Omit credentials
and use a matching Satellite listener. The regular Companion web UI
serves a different protocol. IPv6 literals and `wss://` are unsupported.

The ID follows the ESP. Moving the Deck to a second bridge creates a
separate surface. With USB disconnected for three seconds, deckz
removes its surface and waits for the Deck to return. A short USB reset
normally keeps the session alive. Enable **Keep surface without USB**
for a virtual surface that still accepts ESPHome taps without a Deck.
This option defaults off. Previously saved Companion surfaces may
remain listed as disconnected.

A nonempty host reserves all keys for Companion, including during
reconnects and invalid configuration. The center key shows **OFFLINE**
on link loss and the remaining keys clear. Registration retries after
a timeout, including after a fast OTA reboot. Clear **Companion host**
to return to standalone mode. Key settings and hosts persist through
restarts. The image caches live in RAM.

### Image formats and caching

**Satellite bitmap format** defaults to **Auto**. On a compatible
server it prefers lossless WebP, then PNG, then RGB. Force **RGB** to
troubleshoot decoding or pick **PNG** or **WebP** for a comparison.
If a requested format is unavailable, the bridge uses RGB. Check
**Satellite API** and **Negotiated bitmap format** after reconnecting.
Changing the format or preview setting starts a fresh session.

deckz reuses identical images locally on every supported version.
The separate **Satellite bitmap cache preview** switch defaults off.
It lets a development server send short image IDs instead of full
bitmap payloads. Enable it on a test surface and check **Bitmap cache
active**. Visit two pages, then return to the first. **Bitmap ID hits**
should rise for repeated cacheable art. Changing values and large
animations may still transfer complete images.

Companion 5.1.5 uses API 1.14 and cannot activate this preview. It
keeps sending images even when the switch is on. The preview needs
API 1.16 or later in the 1.x series, `BITMAP_CACHE=1` and a successful
budget acknowledgement. The [compatibility test](BUILDING.md#satellite-preview-test)
pins the development revision. The protocol may change before release.

If an ID is unknown, deckz discards the connection and requests complete
images on reconnect. A failed image decode also selects RGB. Change
format or toggle the preview to retry negotiation. Use **Bitmap ID
misses**, **Bitmap ID evictions** and **Image errors** to distinguish a
failed reference, normal cache turnover and a rejected image.

### Companion controls

Open the surface settings in Companion. **Brightness** sends a USB
feature report from 0 to 100%. A setting of zero can darken every key.
**Applied brightness** is the last acknowledged command. It reads
`-1` until the Deck acknowledges one. It is not a light measurement.

* **Dim while locked** applies **Locked brightness limit (%)** only on
  the keypad. The default is off with a limit of 25%. A lower normal
  setting stays lower. Idle limits still apply when the keypad unlocks.
* **Brightness limit** takes a Companion expression. A result from 1
  to 100 caps brightness. An empty value clears that cap. The lowest
  active limit wins.
* Map **USB attached**, **Bridge uptime in seconds**, **Images delivered**,
  **Image format**, **Bitmap ID hits** or **Applied brightness** to
  your own custom variables. Values refresh on registration, on USB
  changes and every **Diagnostics interval (seconds)**, default 30,
  range 5 to 300. Bindings are optional.
* **Allow navigation from ESPHome** lets Companion accept the **Previous
  Companion page** and **Next Companion page** requests. This option
  defaults off. Requests are suppressed while locked.

The optional **Firmware notice URL** in ESPHome advertises a public
HTTPS link in Companion. Only set it when an update is available. Clear
the field to withdraw the notice. This does not install firmware.
Use ESPHome for OTA. Never enter private credentials or tokens in a URL.

### Idle dimming and sleep

In Companion, open **Surfaces**, select the connected deckz surface and
edit its settings. Each Deck has its own timer. Both timeouts count from
the last physical key release. With the defaults, the Deck spends two
minutes at normal brightness, three minutes dimmed and then goes black.
No PIN is required unless you separately enable Companion's PIN lock.

| Surface setting | Default | Range |
| --- | --- | --- |
| Dim after (seconds, 0 disables) | 120 | 0–86400 |
| Dim brightness (%) | 15 | 1–100 |
| Sleep after (seconds, 0 disables) | 300 | 0–86400 |
| Sleep brightness (%) | 0 | 0–100 |
| First press only wakes a black sleeping display | On | On or off |
| Idle fade (ms) | 500 | 0–10000 |

* **Dimmed or visibly sleeping** — the first physical press restores
  brightness and runs the key immediately. Its release goes through too.
* **Sleeping at 0%** — by default the first press only wakes the Deck.
  Release all keys before pressing again. The entire wake gesture stays
  local, including any overlapping keys. It cannot enter a PIN digit.
  Turn off the wake-only option to run an action on that first press.
* A held key keeps the Deck awake. Live feedback, page changes, remote
  ESPHome taps and other surfaces do not reset this timer. Sleep affects
  only the display. The bridge stays online and the latest artwork
  returns on wake. Companion still enforces any PIN lock.
* Use zero for either timeout to skip that stage, or both to stay awake.
  Sleep takes priority if it comes first. The levels are ceilings, so
  neither stage can brighten the Deck. A zero fade changes levels instantly.
  Wake restores the current Companion brightness subject to active limits.
  Setting Companion's normal **Brightness** to zero keeps it at zero.

Check **Display state** and **Applied brightness** in ESPHome. The state
changes when a fade begins. The acknowledged brightness can follow a few
seconds later. Standalone mode has no Companion idle timer.

### Companion PIN lock

When Companion locks the surface, deckz replaces the page with a numeric
keypad. The layout matches Companion's 15-key Stream Deck in landscape.

```text
┌──────┬─────┬─────┬─────┬─────┐
│      │  7  │  8  │  9  │     │
├──────┼─────┼─────┼─────┼─────┤
│ Lock │  4  │  5  │  6  │  0  │
├──────┼─────┼─────┼─────┼─────┤
│      │  1  │  2  │  3  │     │
└──────┴─────┴─────┴─────┴─────┘
```

Press the physical number keys. The amber lock shows up to eight dots
as Companion acknowledges digits. The lock and blank corners take no
input. Companion checks the PIN and restores the page automatically.
If the dots clear and the keypad stays up, start a fresh entry.
There is no Enter key. Web and ESPHome **Tap** buttons cannot enter
digits. In portrait, the lock is above the keypad and zero is below it.

Use a PIN unique to Companion. Satellite TCP and WebSocket send individual
digits in clear text. Restrict it to a trusted network and keep verbose
protocol logs private. The PIN is configured in Companion. Never put it
in the ESPHome configuration or publish it in a diagnostic report.

## Reading diagnostics

| Reading | Meaning |
| --- | --- |
| Satellite received | Incoming protocol bytes, including text and image payloads. |
| JPEG encodes / Local image reuse | Satellite render jobs completed and identical payloads reused before decoding. A blank can count as an encode. |
| Superseded images | Queued key assignments replaced while rendering. Press and release events have separate queues. |
| Last / Total encode time | Microseconds for bitmap unpacking, decoding, rotation and JPEG encoding, excluding USB. |
| Page render time / Page USB time | Milliseconds since a Satellite clear to the last render or USB completion in a five-second window. An unchanged page can have zero USB time. |
| Max input queue delay | Longest queue wait in microseconds on the bridge. Excludes HID polling, network transit and server execution. |
| Input drops | Lost USB snapshots or ESPHome queue entries. Check after heavy activity. |
| Minimum internal heap / Minimum PSRAM | Lowest free bytes reported by the allocator since boot. |
| Minimum network stack / Minimum render stack | Task stack headroom in bytes. Zero before a sample is available. |

These readings are sampled independently every five seconds. Inspect them
after a quiet interval. Updates during a page measurement can extend it.
The timers measure work on the bridge, excluding the time before Companion
sends the clear. Counters reset on reboot. The byte and cumulative time
counters wrap at 2³². [Test results](PERFORMANCE.md) include a comparison
of both board profiles.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Dark Deck | Check **Display state** and **Applied brightness**. If [sleep](#idle-dimming-and-sleep) is active, wake it with a harmless key. If the Deck has no power, stop and check [VBUS and wiring](HARDWARE.md). |
| Ethernet node missing | Check the PoE module, switch port, link and DHCP lease. Use the lease address if mDNS does not cross subnets. |
| Network logs fail | For Ethernet, check the API key and TCP 6053. A request to `/events` uses the web server. Check that you selected the Ethernet YAML with `api:` enabled. |
| USB connected stays off | Verify data cable, VID:PID and the selected profile’s logs. Try **Reset USB** after checking power. A startup failure marks the component failed. Check the first USB or worker error before restarting. |
| Blank images | Watch **Images delivered** and **USB attachments**. Check Companion connectivity and page content. |
| Companion disconnects | Check USB presence, the listener, routing and the firewall. The regular web UI uses a different port. |
| Offline key | Correct the configured host or restore the Satellite link. Clear the host only when you intend to run standalone actions. |
| Preview stays inactive | Check the server API, advertised capabilities and **Bitmap ID misses**. Companion 5.1.5 always uses full images. |
| All 15 keys show padlocks | Update the bridge firmware and reconnect Satellite. Older deckz builds receive generic lock artwork and cannot submit digits. Check that the server supports Satellite PIN entry. |
| MQTT linked stays off | Check broker access and anonymous client policy. Leave MQTT disabled if your broker requires credentials. |

**Trust boundary.** Web Digest authentication does not encrypt HTTP.
The Satellite and MQTT connections also lack TLS. Restrict access to
trusted devices, limit outbound webhook destinations, avoid credentials
in URLs and never expose the bridge directly to the internet. Anyone
with web access and the password can trigger actions and set destinations.
