#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// Runtime configuration for the Cheap Yellow Hotspot.
//
// The access-point credentials below are compiled-in defaults. If a /config.ini
// file is present on the SD card, its [wifi] ssid/password fields override them
// at boot. The format matches the YamuraLog logger's config.ini, so the same
// file can configure both devices (the logger connects to this AP).
//
//   [wifi]
//   ssid=YamuraLog
//   password=PeteAron
//
//   [time]
//   utc_offset=-4      ; local = UTC + offset, in hours (e.g. EDT = -4, IST = 5.5)
//
// Sections/keys are case-insensitive; lines starting with '#' or ';' are
// comments. Other sections (e.g. [ftp], [drivers]) are ignored here.

#define CFG_STR_LEN 64

extern char AP_SSID[CFG_STR_LEN];
extern char AP_PASSWORD[CFG_STR_LEN];

// Offset of the RTC's local time from UTC, in SECONDS (local = UTC + offset).
// The NTP server subtracts this to serve UTC. Default 0 (RTC already UTC).
extern long UTC_OFFSET_SECONDS;

// Load /config.ini (or another path) from the SD card, overriding the AP
// credentials above. Must be called after SD.begin(). Returns true if the file
// was found and read, false otherwise (defaults remain in effect).
bool LoadConfigFromSD(const char* path);

#endif // CONFIG_H
