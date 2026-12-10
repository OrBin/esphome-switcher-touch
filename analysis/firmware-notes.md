# Switcher Touch (S204): ESP8266 ↔ Nuvoton protocol

The ESP8266 talks to the Nuvoton N76E003 over UART0 (GPIO1 TX, GPIO3 RX), 38400 8N1. The stock firmware calls the
Nuvoton "MCU" and never names the chip. The ESPHome component `switcher_mcu` keeps this term.

## Frame

```
FE F0 | LEN_hi LEN_lo | FLAG | 00 | CMD | DATA... | CS_hi CS_lo | FE F1
LEN  = total frame length - 4  (= len(DATA) + 7), big-endian
FLAG = 0 for a request, 1 for an ACK
CS   = 16-bit sum of all bytes from LEN_hi through the last DATA byte, big-endian
```

Example: `FE F0 00 0C 00 00 41 00 00 00 FF FF 02 4B FE F1`, where 0x0C + 0x41 + 0xFF + 0xFF = 0x024B.

## Commands

| Direction | CMD | Payload | Meaning |
|---|---|---|---|
| Nuvoton → ESP | 0x41 | `d0` = actual relay state (`00` off, `01` on), `d1..d4` = big-endian u32 `raw` | Status, about once per second. `raw` = power-meter value, `0xFFFF` = no reading. Watts = K / raw (see hardware-notes.md) |
| Nuvoton → ESP | 0x55 | none | Heartbeat, about every 5 s |
| ESP → Nuvoton | ACK | none, FLAG=1, CMD echoed | The ESP must ACK every 0x41 and 0x55 |
| ESP → Nuvoton | 0x04 | `1E 01 04` | Sent once at boot. Meaning unknown |
| ESP → Nuvoton | 0x01 | 1 byte | LED bitmask, see below |
| ESP → Nuvoton | 0x02 | 1 byte | Relay, **inverted**: `00` = on, `01` = off |
| Nuvoton → ESP | ACK of 0x02 | 1 byte | Actual relay state, not inverted: `00` off, `01` on |

ACK frame: `FE F0 00 07 01 00 <CMD> CS FE F1`. The stock firmware sends `0x01` and `0x02` on every change, and again
about every 30 s.

## LED bitmask (0x01)

| Bits | LED |
|---|---|
| 0x40 | Status |
| 0x02 | Red (relay on) |
| 0x20, 0x10, 0x08, 0x04 | Timer bar. 1-4 segments = `0x20`, `0x30`, `0x38`, `0x3C` |

## Resets

If the ESP stops sending ACKs, for example in ROM download mode, it gets an external reset every 10-20 s. The Nuvoton
is almost certainly the source, but this is not proven. To use esptool, hold the Nuvoton TEST pad to GND at power-on.
The Nuvoton then stays silent. TEST can be released after boot.
