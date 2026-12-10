# Switcher Touch (S204-MB-V1.1): ESP8266 hardware usage

Source: a 1 MB flash dump of a device with app 5.24, and tests on the live device.

## GPIO

| GPIO | Use |
|---|---|
| GPIO1 / GPIO3 | UART0 TX / RX: link to the Nuvoton, 38400 8N1, not swapped |
| GPIO2 | UART1 TX: debug log, 38400 |
| GPIO4 | Center touch pad, through a small touch IC. Input with pull-up, active low |
| GPIO5 | WiFi touch pad. Input with pull-up, active low |
| GPIO15 | Touch IC reset: a HIGH pulse resets the touch IC. Must stay low at boot |
| GPIO0, 12, 13, 14, 16 | Not used |

The ESP drives no LED or relay pin directly. It sends the LED and relay state to the Nuvoton over UART
(see firmware-notes.md). Both touch pads reach the ESP directly, not through the Nuvoton.

For replacement firmware: put the Nuvoton link on UART0 and the logger on UART1, or turn serial logging off.
A logger on UART0 writes into the Nuvoton link.

## Stock touch behavior

- Center pad: a press of 100-1999 ms toggles the relay. A hold of s seconds (2 s or more) turns it on with an
  off-timer of `min((s-1)*900, 3600)` seconds: 15 / 30 / 45 / 60 min.
- WiFi pad: a short press logs "[Wifi Key Press]". A hold of 2-7 s starts SmartConfig and switches the relay off.
  A hold of more than 7 s starts AP config.
- A hold of more than 60 s on either pad resets the touch IC.

## Stock settings used by this project

The stock settings live at flash 0x7D000, with a backup copy at 0x7E000.

| Flash offset | Type | Meaning | Value |
|---|---|---|---|
| 0x7D70E | u32 | Power calibration K: watts = K / raw | Default 10,000,000. Factory calibration replaces it |
| 0x7D716 | u8 | Calibrated flag: 1 = K is a factory calibration | 1 |
| 0x7D6DE | u32 | Auto-off time in seconds | Default 10800 (3 h) |
