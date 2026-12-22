# Satellite image performance

The default **Auto** setting prefers lossless WebP. It used the fewest
bytes for this test artwork and had the shortest median render time on
both profiles. The [bitmap ID preview](USAGE.md#image-formats-and-caching)
can reduce repeated work further on a compatible server.

## Full image delivery

These are medians across the first visits to three distinct 15-key
pages. Each page was cleared and sent as a burst. All three formats
used the same 72 × 72 RGB pixels per key. Time starts when deckz
processes the clear.

| Format | Wi-Fi render | Ethernet render | Ethernet through final USB transfer |
| --- | ---: | ---: | ---: |
| RGB | 814 ms | 1,165 ms | 1,225 ms |
| PNG | 633 ms | 881 ms | 1,034 ms |
| Lossless WebP | 529 ms | 700 ms | 970 ms |

The Wi-Fi board ran as a virtual surface without a Deck. The Ethernet
board drove a Stream Deck MK.2 Scissor over USB while receiving data
through the W5500. Compare formats within each column. The hardware
and workloads differ between columns. USB delivery includes the render
time. These measurements exclude server rendering, time to the first
message and any LCD refresh after the final transfer.

For the first page, image fields alone totaled 311,040 bytes for RGB,
152,226 for PNG and 146,065 for WebP. This includes Base64 and compressed
data URL prefixes. Headers, framing and network overhead are excluded.

## Repeated pages

On Ethernet, visiting page A, then B, then A again yielded 15 bitmap
ID hits and zero new JPEG encodes on the return to A. The last render
completed in 28 ms and the last USB transfer in 645 ms. USB still had
to deliver all 15 changed images. Repeating an unchanged page yielded
15 hits, zero new encodes and zero USB writes. These are individual
observations. They depend on the exact artwork and cache occupancy.

On Wi-Fi, five alternating cached page returns took 15.8–17.6 ms with
power saving disabled. With light power saving they took 19.4–355.9 ms.
The sample is small and access point buffering varies. The test did
not measure power consumption.

## Test conditions and reproduction

* ESPHome 2026.12.2, ESP-IDF 5.5.6 and the two [board profiles](HARDWARE.md).
  The isolated TCP peer used the [development Satellite implementation](https://github.com/bitfocus/companion/tree/edc65458102452972d115ace64924c969678d95f/companion/lib/Service/Satellite)
  for protocol encoding, style selection, ID generation, budgets and
  evictions. It used the Companion 5.1.5 image encoder for the source
  images. This exercised API 1.17 independently of the 5.1.5 server.
* Use synthetic static artwork, including shaded backgrounds, small text,
  gauges and toggles. Disable real actions, feedback changes and animations.
  Send a clear followed by 15 key states. Repeat with the same RGB pixels
  and a fresh connection for each format. Check identical decoded pixels.
* Allow at least five seconds for diagnostics to settle between samples.
  Record **Page render time**, **Page USB time**, **JPEG encodes** and
  **Images delivered**. Keep status updates and other drawings out of
  the measurement window. See [diagnostics](USAGE.md#reading-diagnostics).
* Enable the preview and revisit two pages before the cache fills.
  Repeat with enough additional artwork to force evictions. Check
  **Bitmap ID hits**, **Bitmap ID evictions** and **Bitmap ID misses**.
  The [automated test](BUILDING.md#satellite-preview-test) covers the
  protocol without benchmarking hardware.
* For an input stress check, send 120 simulated taps over the ESPHome
  API while delivering four pages back to back. The isolated Ethernet
  run delivered 240 edges with zero reported drops. This checks the
  queue and protocol path. It does not measure physical key latency.
