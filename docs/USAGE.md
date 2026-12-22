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
edges and triggers the configured action.

Set **MQTT host** to a broker hostname or IPv4 address. The client uses
anonymous TCP on port 1883. With the broker connected, a key publishes
`DOWN` and `UP` at QoS 1 to `deckz/key/1` through `deckz/key/15`.
Publish up to ten bytes to `deckz/label/1` to override the first label.
An empty payload clears the override. Overrides are in RAM and leave
the webhook intact. Retained broker messages may reapply on reconnect.
Separate brokers or topic changes are needed for independent decks.

```sh
mosquitto_sub -h broker.example -t 'deckz/key/+' -v
mosquitto_pub -h broker.example -t deckz/label/1 -m LIVE
```

## Companion Satellite

1. Enable the Satellite TCP service in Bitfocus Companion and allow
   inbound TCP 16622 from the bridge. Companion runs on a separate host.
2. Enter its hostname or IPv4 address in **Companion host** without a
   scheme or port. Look for **Companion linked** and the 5 × 3 surface
   in Companion's **Surfaces** view. The ID starts with `deckz-`.
3. Configure the surface in Companion and change a button to confirm
   image delivery. The prototype was tested with Companion 5.1.5.

Moving the same Deck to a second ESP creates a separate Satellite
surface. Select the desired page on the new surface. The original
bridge can remain connected to Companion with its USB port empty.

After an OTA reboot, allow time for the previous Satellite session to
expire. Unacknowledged registrations are retried automatically. Check
**Companion linked** separately from **USB connected**. A bridge can
register with Companion before a Deck is plugged in.

A configured host reserves all keys for Companion even during reconnects.
Standalone actions stay disabled to avoid unintended triggers. Clear the
host field to return to standalone mode. Key settings and hosts persist
through restarts, while the image cache is volatile.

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

Use a PIN unique to Companion. Satellite TCP sends individual
digits in clear text. Restrict it to a trusted network and keep verbose
protocol logs private. The PIN is configured in Companion. Never put it
in the ESPHome configuration or publish it in a diagnostic report.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Dark Deck | Stop and check [VBUS and wiring](HARDWARE.md). |
| Ethernet node missing | Check the PoE module, switch port, link and DHCP lease. Use the lease address if mDNS does not cross subnets. |
| Network logs fail | For Ethernet, check the API key and TCP 6053. A request to `/events` uses the web server. Check that you selected the Ethernet YAML with `api:` enabled. |
| USB connected stays off | Verify data cable, VID:PID and the selected profile’s logs. Try **Reset USB** after checking power. |
| Blank images | Watch **Images delivered** and **USB attachments**. Check Companion connectivity and page content. |
| Companion disconnects | Check routing, the TCP listener and firewall. A running web UI alone does not establish Satellite connectivity. |
| All 15 keys show padlocks | Update the bridge firmware and reconnect Satellite. Older deckz builds receive generic lock artwork and cannot submit digits. Check that the server supports Satellite PIN entry. |
| MQTT linked stays off | Check broker access and anonymous client policy. Leave MQTT disabled if your broker requires credentials. |

**Trust boundary.** Web Digest authentication does not encrypt HTTP.
The Satellite and MQTT connections also lack TLS. Restrict access to
trusted devices, limit outbound webhook destinations, avoid credentials
in URLs and never expose the bridge directly to the internet. Anyone
with web access and the password can trigger actions and set destinations.
