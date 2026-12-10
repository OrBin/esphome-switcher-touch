# Tools for the live device

| Script | Use |
|---|---|
| `sniff_frames.py PORT SECONDS` | Decode the UART frames between the ESP8266 and the Nuvoton (`FE F0 ... FE F1`, 38400 baud): command, data, checksum check, time. Connect the USB-TTL adapter GND to the board GND, and the adapter RX to one line: board TX (ESP to Nuvoton) or the Nuvoton TX (Nuvoton to ESP). Needs `pyserial`. |
| `apiwatch.py HOST SECONDS` | Connect to the ESPHome API and print state changes, touch events and `switcher_mcu` logs in one timed stream. Needs `aioesphomeapi` and the API key in `$K`. |
| `watch_loop.sh HOST SECONDS LOGFILE` | Run `apiwatch.py` again after each disconnect (reboot, power cut, OTA). Reads the API key from `esphome/secrets.yaml`. Set `$PYTHON` to a Python with `aioesphomeapi`. |

The API tools work only with the ESPHome firmware. The stock firmware has no ESPHome API.
