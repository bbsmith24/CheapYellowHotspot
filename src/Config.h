#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// Project-wide debug verbosity. Defined here (not in CheapYellowHotspot.h) so
// Config.cpp - which includes only Config.h - sees it too; otherwise its
// #ifdef DEBUG_VERBOSE blocks would silently never compile. Uncomment to enable
// verbose Serial logging. NOTE: verbose output prints AP/station credentials in
// plaintext - leave off except when actively debugging.
//#define DEBUG_VERBOSE
//#define DEBUG_EXTRA_VERBOSE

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
//   utc_offset=-4          ; local = UTC + offset, in hours (e.g. EDT = -4, IST = 5.5)
//   ntp_server=pool.ntp.org
//
//   [station]              ; upstream internet WiFi, used only to set a lost RTC
//   ssid=HomeNetwork
//   password=hunter2
//
// Sections/keys are case-insensitive; lines starting with '#' or ';' are
// comments. Other sections (e.g. [ftp], [drivers]) are ignored here.

#define CFG_STR_LEN 64

extern char AP_SSID[CFG_STR_LEN];
extern char AP_PASSWORD[CFG_STR_LEN];

// Offset of the RTC's local time from UTC, in SECONDS (local = UTC + offset).
// The NTP server subtracts this to serve UTC. Default 0 (RTC already UTC).
extern long UTC_OFFSET_SECONDS;

// Upstream (internet) WiFi + NTP server, used ONLY to set the RTC when it has
// lost its time. Leave STA_SSID empty to skip the sync (falls back to build time).
extern char STA_SSID[CFG_STR_LEN];
extern char STA_PASSWORD[CFG_STR_LEN];
extern char NTP_SERVER_HOST[CFG_STR_LEN];

// Battery indicator ([battery] in config.ini). BATTERY_ADC_PIN < 0 hides it.
// Pack voltage = analogReadMilliVolts(pin) * divider; % maps empty_mv..full_mv.
// Set full/empty for your chemistry (per cell: alkaline ~1550/900 mV, NiMH
// ~1350/1000 mV) and cell count. Use an ADC1 pin (35/36/39; 34 = light sensor).
extern int   BATTERY_ADC_PIN;
extern float BATTERY_DIVIDER;
extern int   BATTERY_FULL_MV;
extern int   BATTERY_EMPTY_MV;

// Load /config.ini (or another path) from the SD card, overriding the AP
// credentials above. Must be called after SD.begin(). Returns true if the file
// was found and read, false otherwise (defaults remain in effect).
bool LoadConfigFromSD(const char* path);

#endif // CONFIG_H
