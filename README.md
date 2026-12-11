# ESPHome for the Switcher Touch (S204)

ESPHome firmware for the Switcher Touch V4 water-heater switch (boards S204-MB-V1.1 / S204-PB-V1.2).
The ESP8266 runs ESPHome. The Nuvoton N76E003 keeps its stock firmware and drives the relay and LEDs.
ESPHome talks to it over UART0 (38400 8N1). The protocol is in [analysis/firmware-notes.md](analysis/firmware-notes.md).

> [!WARNING]
> **This device switches mains voltage and a high-current load.** Do not work on it while it is connected
> to mains. Do the serial work on the bench, with the main board removed from the power board and a 3.3 V
> bench supply. Never connect a serial adapter while the board is connected to mains. Installation in the wall
> must be done by a qualified electrician, with the breaker off.

## Disclaimer

- This is an independent project. It is not affiliated with, endorsed by or supported by the maker of
  Switcher products. "Switcher" and related names are trademarks of their owners.
- Replacing the firmware can void the warranty and removes the vendor app and cloud features.
- You can return to the stock firmware only with a flash dump of **your own** device, made before the
  first flash. This repo does not include stock firmware. A dump holds WiFi credentials and device keys:
  do not share it.
- The protocol and hardware notes come from observation of a device the author owns, for
  interoperability. They can be wrong for other hardware revisions.
- The software comes with **no warranty** (see [LICENSE](LICENSE)). You use it at your own risk.

## Behavior

All local functions work without WiFi or Home Assistant.

**Center pad:**

| Touch | Result |
|---|---|
| Short (under 2 s) | Toggle the heater. On uses the Auto-off time. |
| Hold 2 / 3 / 4 / 5+ s | On with a timer of 15 / 30 / 45 / 60 min (same as stock). "Disable hold timer" makes a hold a plain toggle. |

**WiFi pad:** short press and 2-10 s hold only send events to Home Assistant. A hold of 10 s or more opens
an open setup AP named `switcher-touch` with a captive portal, next to the normal WiFi link. The AP closes
after 10 min, or when the device connects to the network you saved. ESPHome also opens the same fallback AP
by itself after about 1 min without WiFi.

**LEDs:**

| LED | Meaning |
|---|---|
| Status | Solid: WiFi connected. Blink 250 ms: no WiFi. Blink 125 ms: setup AP open. |
| Red | Heater on. |
| Timer bar | Time left for a hold timer or a timed on: 1-4 segments for up to 15 / 30 / 45 / more than 45 min. |

**After a power cut:** the heater stays off ("Power-on state" = Always off, the default), or returns to its
last state (Restore). Restore keeps the original off time: the heater stays off until the clock arrives from
Home Assistant, then turns on for the time left, or stays off if the off time passed. Without a clock for 2 min,
it turns on with the full Auto-off time.

## Home Assistant

| Entity | Use |
|---|---|
| Boiler | Requested relay state. Turning it on uses the Auto-off time. |
| Off at | Scheduled switch-off time, or unknown when the timer is inactive. |
| Auto-off | Minutes until auto-off after a normal on (0 = never). Default 180, like stock. |
| Timer duration + Start timer | Turn on for a set time (default 20 min). |
| Touch | Events: `center_press`, `center_hold`, `wifi_press`, `wifi_hold`, `wifi_setup`. |
| Power-on state, Disable hold timer | Settings, see Behavior. |
| Relay actual | Relay state reported by the Nuvoton. Unknown after 10 s without a relay report. |
| Center touch, WiFi touch | Pad state: on while touched. |
| MCU link | Disconnected after 10 s without frames from the Nuvoton. |
| Power | Load power in watts, from the factory calibration (see [Power calibration](#power-calibration)). |
| Energy | Total kWh for the Energy dashboard. Counts on the device. Starts again from 0 after a restart, which HA treats as a meter reset. |
| Power raw | Raw value from the Nuvoton power meter. Diagnostic. |
| Reset reason, WiFi signal, Uptime, Restart, Restart touch chip | Diagnostics. |

Timed on from an automation or script:

```yaml
action: esphome.switcher_touch_turn_on_for
data:
  minutes: 20  # 1-240
```

## Status

Works on the bench and in the wall. Known issues and open items:

- API connections are sometimes refused while the setup AP is open.
- The meaning of the boot command `0x04 1E 01 04` is unknown. The firmware sends it like stock.

## Layout

| Path | Content |
|---|---|
| `esphome/switcher-touch.yaml` | Device config |
| `esphome/components/switcher_mcu/` | External component: Nuvoton protocol, relay, timers, LEDs, setup AP |
| `esphome/secrets.example.yaml` | Copy to `secrets.yaml` and fill in |
| `analysis/firmware-notes.md` | ESP8266 ↔ Nuvoton UART protocol |
| `analysis/hardware-notes.md` | GPIO map, stock touch behavior, stock settings this project uses |
| `analysis/disasm/` | Disassembly helpers for a stock firmware dump |
| `tools/` | Frame sniffer and API watcher for the live device |

## Build and flash

Tested with ESPHome 2026.11.2.

```sh
cd esphome
cp secrets.example.yaml secrets.yaml   # then fill it in
esphome run switcher-touch.yaml --device switcher-touch.local   # OTA
```

`manual_ip` in the YAML is optional. Remove it to use DHCP.

### First flash over serial

The serial pads sit next to the ESP8266, marked `3.3V`, `RX`, `TX`, `GND` and `DOW`. The `TEST` pad is between
the ESP8266 and the Nuvoton, next to the `RST` marking. Work on the main board (S204-MB) alone, removed from the
power board.

Power:

- Power the board from a regulated bench supply: supply + to `3.3V`, supply - to `GND`. Set it to 3.3 V with a
  current limit of at least 0.5 A. With a 0.3 A limit, WiFi does not start.
- Do not power the board from the 3.3 V pin of the USB-serial adapter. It usually cannot supply the WiFi transmit
  peaks, and the ESP8266 then resets.
- Do not use 5 V. It damages the board.

USB-serial adapter: connect the adapter GND to the board `GND` (common ground with the supply). Do not connect the
adapter's power pin. Connect TX/RX crossed: adapter TX to board `RX`, board `TX` to adapter RX. If the adapter has
5 V logic, add level shifting. This divider works:

- Adapter TX → 330Ω + 220Ω in series → board `RX`, with 1kΩ from board `RX` to `GND`.
- Board `TX` → 1kΩ → adapter RX.

Mode pads:

- `DOW` to `GND`: download mode, for the whole serial session.
- `TEST` to `GND`: only at power-on. It keeps the Nuvoton silent, so it does not reset the ESP8266.

Steps:

1. Connect the wires as above, with the supply off.
2. Hold TEST to GND, turn the supply on, then release TEST. The Nuvoton now stays silent and does not reset the ESP.
3. Make a full flash dump first, and keep it (see Disclaimer):
   ```sh
   esptool -p <port> -b 460800 --before no-reset --after no-reset read-flash 0x0 0x100000 stock.bin
   ```
4. Build the image with `esphome compile switcher-touch.yaml` and write it:
   ```sh
   esptool -p <port> -b 460800 --before no-reset --after no-reset write-flash 0x0 \
     .esphome/build/switcher-touch/.pioenvs/switcher-touch/firmware.bin
   ```
   To go back to stock, write your own dump instead.
5. Disconnect DOW from GND and power-cycle. Later updates go over WiFi (OTA).

### Power calibration

Power uses the same formula as stock: `watts = K / raw`. K is the factory calibration from the stock settings
(u32 at flash offset `0x7D70E`), set in `power_calibration`. The value in the YAML comes from one device. Each
device might have its own K, so use the value from your own dump if you have one.

## Credits

- The TEST-pad trick comes from Giddi's write-up on the Switcher V2:
  [part 1](https://giddi.net/posts/inside-a-switcher-v2-part-1-overview/),
  [part 2](https://giddi.net/posts/inside-a-switcher-v2-part-2-mapping-and-extracting/).
- Built on [ESPHome](https://esphome.io).

## License

MIT, see [LICENSE](LICENSE).
