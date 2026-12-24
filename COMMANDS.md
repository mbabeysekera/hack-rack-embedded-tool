# Hack-Rack Serial Command Reference

All control happens over the USB serial port.

- **Port:** the ESP32 CDC/UART (e.g. `COM6`)
- **Baud:** `115200`
- **Line ending:** every command must end with a newline (`\n`)

There are three top-level forms: `AT`, `AT+NAME?`, and `AT+CMD=<command>`.
Everything in the tables below is the `<command>` part of `AT+CMD=`.

Unrecognized input logs `Unknown command`. Each accepted command echoes `OK`.

---

## Handshake / identity

| Send | Does |
|------|------|
| `AT` | Marks the PC as connected (status flag + "Connected to PC" log) |
| `AT+NAME?` | Returns the device name `Cygnuz RFX` |

## GSM (SIM800)

| Send | Does |
|------|------|
| `AT+CMD=GSM_ENABLE` | Turns the cellular radio on (`CFUN=1`); the status bar then shows live signal |
| `AT+CMD=GSM_DISABLE` | Flight mode (`CFUN=4`), radio off, UART bus cut |
| `AT+CMD=GSM_SIG` | One explicit verbose signal read (`+CSQ`) to the log |
| `AT+CMD=GSM_REG` | Polls `AT+CREG?` until registered (or 30 s timeout) |
| `AT+CMD=GSM_SMS=<number> <message>` | Sends an SMS; waits for network registration first |
| `AT+CMD=GSM_AT=<raw AT>` | Raw AT passthrough to the SIM800 for debugging |

**Examples**

```
AT+CMD=GSM_SMS=+94716629355 hello world
AT+CMD=GSM_AT=AT+CSQ
AT+CMD=GSM_AT=AT+CREG?
```

> `GSM_SMS=` splits on the **first space**: the number is the first token, the
> message is everything after it. The number must contain no spaces.

## GPS (NEO-6M)

| Send | Does |
|------|------|
| `AT+CMD=GPS_ENABLE` | Starts reading; logs one `GPRMC <lat> <lon>` line per fix (~1 Hz) |
| `AT+CMD=GPS_DISABLE` | Stops reading, UART bus cut |

## nRF24 — single radio / TX

| Send | Does |
|------|------|
| `AT+CMD=NRF_TX` | Sends one test payload via `radio_02` (ok/fail logged) |
| `AT+CMD=NRF_CARRIER=<ch>` | Single static carrier on `radio_02`, channel `0`–`80` |
| `AT+CMD=NRF_SCAN` | Passive 2.4 GHz spectrum scan (RX only, radiates nothing) |
| `AT+CMD=NRF_STOP` | Stops the carrier **or** the scan, radios back to standby |

> nRF channel number maps to frequency as `freqMHz = 2400 + ch`.
> e.g. `AT+CMD=NRF_CARRIER=26` = 2426 MHz.

### Spectrum analyzer (`NRF_SCAN`)

A receive-only energy scan of the whole band (nRF ch `0`–`125` = 2400–2525 MHz).
All three radios scan a third of the band each and read the Received Power
Detector (signal `> -64 dBm`) per channel; hits accumulate over a frame.

- **TFT:** live bar graph in the bottom panel (green → yellow → red by energy),
  a peak-frequency readout (`pk <MHz>M`, or `quiet`), and faint markers at
  Wi-Fi channels 1 / 6 / 11.
- **Serial:** one histogram line per frame, `spec ` followed by one hex digit
  (`0`–`F`) per channel from 2400 MHz upward.
- It transmits nothing, so it is always safe to run. `NRF_STOP` ends it and
  restores the log panel. Scan and the TX carrier/jammer are mutually exclusive.
- Tunables in `nrf_node.h`: `NRF_SCAN_LOW` / `NRF_SCAN_HIGH` (range),
  `NRF_SCAN_DWELL_US` (per-channel listen), `NRF_SCAN_FRAME` (sweeps per frame).

## BLE / 2.4 GHz — 3 radios

| Send | Does |
|------|------|
| `AT+CMD=BLE_ADV` | 3 static carriers parked on BLE advertising channels 37/38/39 (nRF ch 2/26/80) |
| `AT+CMD=BLE_SWEEP` | 3-radio continuous carrier sweep across the 2.4 GHz band |
| `AT+CMD=BLE_STOP` | Stops all carriers, radios back to standby |

## WiFi — provisioning portal

The device hosts a Wi-Fi setup page so no SSID/password is hard-coded.

**Provisioning (from a phone/laptop):**

1. Join the Wi-Fi network **`Cygnuz-RFX-Setup`** (WPA2 password **`cygnuzrfx`**).
2. A captive page opens automatically; or browse to **`http://192.168.4.1`**.
3. Pick your network (scanned list) or type the SSID, enter the password, and
   **Save & Connect**. Credentials are stored in NVS and reused on every boot.
4. The device joins as a station (AP + STA run together); the obtained IP is
   logged and shown on the TFT.

**Serial side:**

| Send | Does |
|------|------|
| `AT+CMD=WiFi_STATUS` | Logs STA status (SSID + IP, or "not connected") and the AP IP |
| `AT+CMD=WiFi_FORGET` | Clears the saved credentials and drops the STA link |

> HTTP only — the setup AP's WPA2 encrypts the link while you enter credentials,
> which is sufficient for this local/bench tool; no TLS.
> The nRF jammer is intentionally **not** controlled from the web page: a
> 2.4 GHz jam knocks out this same Wi-Fi link, so jamming stays on the serial
> `NRF_` / `BLE_` commands.

---

## Notes

- `NRF_STOP` and `BLE_STOP` call the same stop routine, so either one ends any
  active carrier or sweep.
- `BLE_ADV`, `BLE_SWEEP` and `NRF_CARRIER` key real transmitters and stay on
  until you send a stop command — the firmware does **not** auto-stop them.
- A constant carrier is unmodulated RF energy and disrupts shared 2.4 GHz
  spectrum (Wi-Fi / BLE / Zigbee). Keep transmissions on a bench, into a dummy
  load / shielded setup, or only against your own test devices. Operating an
  RF jammer against equipment you do not own is unlawful in most jurisdictions.
- Sweep tunables live in `nrf_node.h`: `NRF_SWEEP_LOW` / `NRF_SWEEP_HIGH`
  (band limits), `NRF_SWEEP_DWELL_MS` (per-hop dwell), and `NRF_SWEEP_RESTART`
  (hop strategy; 0 = continuous carrier + dwell, the default).
