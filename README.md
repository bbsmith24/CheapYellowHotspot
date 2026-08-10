# Cheap Yellow Hotspot

A WiFi access point for the YamuraLog data-logger fleet, running on a **Cheap
Yellow Display** (Sunton **ESP32-2432S028**, 2.8" ILI9341 240×320). It lets the
loggers and a viewer device talk to each other when no other network is
available.

It also:
- shows connected stations (IP + RSSI) and the current time on the TFT,
- keeps time with a **PCF8563 RTC** (seeded from the firmware build time),
- serves **NTP** so other devices can sync their clocks from it, and
- optionally shows a **battery gauge** (top-right of the TFT) when a pack-voltage
  divider is wired to an ADC pin.

## Hardware

- Sunton ESP32-2432S028 ("Cheap Yellow Display"), 2.8" ILI9341
- Optional PCF8563 RTC on the I²C expansion header: **SDA = IO22, SCL = IO27**
  (`3V3` and `GND` to the module)

## Configuration (`config.ini` on the SD card)

Copy `config.ini.sample` to the SD card as `/config.ini`. It overrides the
compiled defaults at boot:

```ini
[wifi]
ssid=YamuraLog
password=PeteAron         ; AP password, min 8 chars

[time]
utc_offset=-4             ; local = UTC + offset (hours); NTP is served as UTC
ntp_server=pool.ntp.org   ; used for the RTC bootstrap below

[station]                 ; optional upstream WiFi, only to set a lost RTC
ssid=HomeNetwork
password=hunter2

[battery]                 ; optional TFT battery gauge; adc_pin=-1 disables it
adc_pin=-1                ; free ADC1 pin the divider feeds (35/36/39)
divider=2.5               ; (R1+R2)/R2 of the divider (150K/100K)
full_mv=6000              ; whole-pack mV at 100%
empty_mv=4000             ; whole-pack mV at 0%
```

### RTC time bootstrap

The RTC keeps time on its own backup battery. But when it has **lost its time**
(fresh module, dead battery), the device sets it at boot: if a `[station]`
network is configured, it briefly joins that internet WiFi, gets the time from
`ntp_server`, sets the RTC to local time (using `utc_offset`), then comes up as
the access point — **no reboot**. If no station network is set or the sync
fails, it falls back to the firmware build time. Once the RTC is holding time,
this step is skipped on subsequent boots.

### Battery gauge

A battery icon with the pack **voltage and `NN%`** readout (e.g. `5.42V 73%`)
appears **centered on the row just below the station list**, refreshed each
second (green > 50%, yellow ≤ 50%, red ≤ 20%).
It is **off by default** and only appears once `[battery] adc_pin` points at a
real pin.

The CYD has **no built-in pack-voltage sense**, so wire it yourself: **BAT+ →
resistor divider → a free ADC1 pin**. Use **35, 36, or 39** (input-only, free);
ADC2 pins are unusable while WiFi is running. Size the divider so the pin stays
**under ~3.3 V at a full pack** — `divider = (R1+R2)/R2`.

This build uses **BAT+ → 150K → pin → 100K → GND** (`divider=2.5`): 6.4 V of
fresh alkalines maps to ~2.56 V at the pin (clean headroom, no top-end pinning)
while drawing only **~26 µA**. Because that divider is a high-impedance source
(~60 kΩ, well above the ADC's ~10 kΩ comfort limit), add a **100 nF–1 µF ceramic
cap from the ADC pin to GND** — it acts as a charge reservoir so the ADC's
sample-and-hold reads steadily instead of drooping low. (A low-value pair like
10K/10K needs no cap but drains ~300 µA.)

The firmware averages several calibrated `analogReadMilliVolts` samples,
multiplies by `divider`, then maps `empty_mv`→0% and `full_mv`→100%.

Set `full_mv`/`empty_mv` in **whole-pack millivolts** for your chemistry and cell
count (this build uses 4×AA):

| Pack            | `full_mv` | `empty_mv` | notes                    |
|-----------------|-----------|------------|--------------------------|
| 4× alkaline AA  | `6000`    | `4400`     | 1.5 V/cell full          |
| 4× NiMH AA      | `5400`    | `4400`     | 1.35 V/cell full         |
| 4× NiCd AA      | `5400`    | `4400`     | same as NiMH             |
| 4× NiZn AA      | `7200`    | `5200`     | 1.9 → 1.3 V per cell     |

> **What `empty_mv` represents.** It's the whole-pack voltage the gauge shows as
> 0% — set it to whichever floor comes *first*: the battery's usable-discharge
> cutoff (~1.0 V/cell) **or** the point your power regulator can no longer hold
> 3.3 V. The stock CYD uses an **AMS1117 LDO (~1.1 V dropout)**, so it browns out
> when the pack sags to **~4.4 V** — above a 1.0 V/cell cutoff. That's why the
> alkaline/NiMH/NiCd rows use `4400`: 0% then means "about to cut out," not
> "cells fully flat." NiZn's 1.3 V/cell floor (5200) is already above brownout,
> so it keeps its chemistry value. Powering through a **buck converter** instead
> (holds 3.3 V to a lower input)? Drop `empty_mv` toward the ~4000 chemistry
> floor. Note the 3.3 V rail is the regulator's *output* — downstream of the
> pack — so it never equals `empty_mv` directly.

> **NiZn needs a bigger divider.** A fresh 4× NiZn pack is ~7.6 V, which is
> ~3.04 V at the pin with `divider=2.5` — right at the ADC ceiling. Use
> **200K/100K (`divider=3.0`)** for NiZn to keep headroom.
>
> **Don't gauge "1.5 V" regulated lithium AAs** (TENAVOLTS, EBL 1.5 V, etc.).
> Their internal buck converter holds the output flat until the cell is spent,
> then drops off a cliff — the gauge would read ~100% right up until they quit.

## Networking / fixed IP for the FTP-server host

The hotspot runs the DHCP server for its network. Its own address is
**`192.168.4.1`**, and it hands out **`192.168.4.3`–`192.168.4.254`** to clients.
**`192.168.4.2` is intentionally reserved** — assign it as a **static IP** to the
device that hosts the FTP server (the viewer/phone/PC the loggers upload to), so
the loggers can always reach it at a known address.

Set these values on that device, on the hotspot's WiFi network (default SSID
`YamuraLog`):

| Setting        | Value            |
|----------------|------------------|
| IP address     | `192.168.4.2`    |
| Subnet mask    | `255.255.255.0`  (prefix `/24`) |
| Router/Gateway | `192.168.4.1`    |
| DNS            | `192.168.4.1`    (or leave blank) |

### Windows 10 / 11
1. **Settings → Network & Internet → Wi-Fi**, connect to the hotspot SSID.
2. Click the connected network → **IP assignment → Edit**.
3. Choose **Manual**, turn on **IPv4**, and enter the values above.
4. **Save.**

*(Or: Control Panel → Network Connections → Wi-Fi adapter → Properties →
Internet Protocol Version 4 (TCP/IPv4) → "Use the following IP address".)*

### iOS / iPadOS
1. **Settings → Wi-Fi**, connect to the hotspot SSID.
2. Tap the **ⓘ** next to the network → **Configure IP → Manual**.
3. Enter **IP Address** `192.168.4.2`, **Subnet Mask** `255.255.255.0`,
   **Router** `192.168.4.1`.
4. Tap **Save**.

### macOS
1. **System Settings → Network → Wi-Fi**, connect to the hotspot SSID, then open
   **Details…** for it (older macOS: **System Preferences → Network → Wi-Fi →
   Advanced**).
2. **TCP/IP** tab → **Configure IPv4: Manually**.
3. Enter **IP Address** `192.168.4.2`, **Subnet Mask** `255.255.255.0`,
   **Router** `192.168.4.1`.
4. **OK / Apply.**

### Android
1. **Settings → Network & Internet → Wi-Fi**, connect to the hotspot SSID.
2. Tap the network (gear icon), or long-press it → **Modify network**, then open
   **Advanced options**.
3. Set **IP settings** to **Static** and enter **IP address** `192.168.4.2`,
   **Gateway** `192.168.4.1`, **Network prefix length** `24`, **DNS 1**
   `192.168.4.1`.
4. **Save.**

> Static IP settings are per-network on every platform, so they only apply to
> the hotspot's SSID — your device still uses DHCP on other networks.

## NTP

Point a client's NTP server at the hotspot IP **`192.168.4.1`** to sync time.
Time is served as UTC (RTC local time minus `utc_offset`), ~1-second accuracy.

## Build & flash (PlatformIO)

Open the folder in VS Code with the PlatformIO extension (it reads
`platformio.ini`), then **Build** / **Upload** / **Monitor** (115200 baud). All
display and pin configuration lives in `platformio.ini`.
