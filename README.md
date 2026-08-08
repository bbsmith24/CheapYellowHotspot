# Cheap Yellow Hotspot

A WiFi access point for the YamuraLog data-logger fleet, running on a **Cheap
Yellow Display** (Sunton **ESP32-2432S028**, 2.8" ILI9341 240×320). It lets the
loggers and a viewer device talk to each other when no other network is
available.

It also:
- shows connected stations (IP + RSSI) and the current time on the TFT,
- keeps time with a **PCF8563 RTC** (seeded from the firmware build time), and
- serves **NTP** so other devices can sync their clocks from it.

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
```

### RTC time bootstrap

The RTC keeps time on its own backup battery. But when it has **lost its time**
(fresh module, dead battery), the device sets it at boot: if a `[station]`
network is configured, it briefly joins that internet WiFi, gets the time from
`ntp_server`, sets the RTC to local time (using `utc_offset`), then comes up as
the access point — **no reboot**. If no station network is set or the sync
fails, it falls back to the firmware build time. Once the RTC is holding time,
this step is skipped on subsequent boots.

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
