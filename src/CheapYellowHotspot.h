#include <WiFi.h>
#include <WiFiUdp.h>             // UDP socket for the NTP time server
//#include <AsyncTCP.h>
//#include <ElegantOTA.h>          //
//#include <ESPAsyncWebServer.h>
#include <TFT_eSPI.h>            // https://github.com/Bodmer/TFT_eSPI Graphics and font library for ST7735 driver chip
#include "Free_Fonts.h"          // Include the header file attached to this sketch
#include "SPI.h"
#include <Wire.h>                // I2C for the RTC
#include <SD.h>                  // SD card reader on the display module
#include "Config.h"              // AP credentials, overridable from /config.ini
#include <esp_wifi.h>
#include <esp_err.h>
#include <tcpip_adapter.h>       // legacy API that pairs station MACs with DHCP IPs (core 2.x)
#include <esp_netif.h>
#include "RTClib.h"              // RTC library for ESP32, provides time for NTP server

// DEBUG_VERBOSE / DEBUG_EXTRA_VERBOSE now live in Config.h so both this file and
// Config.cpp see them (Config.cpp does not include this header).

// SD card chip-select pin. The SD reader shares the TFT SPI bus (SCLK 18,
// MOSI 23, MISO 19); only its CS differs. VERIFY this for your module - 5 is the
// common default on ESP32 ST7796 boards but yours may differ.
#define SD_CS 5

// I2C bus for the RTC on the CYD expansion header. The ESP32 default I2C pins
// are SDA=21 / SCL=22, but GPIO21 is the CYD backlight - using the defaults
// dims the screen AND misses the RTC (it's on 22/27). Wire.begin(I2C_SDA,
// I2C_SCL) must run before rtc.begin() so the bus is on these pins.
#define I2C_SDA 22
#define I2C_SCL 27

// NTP server. Other devices on this AP set their NTP server to this AP's IP
// (192.168.4.1) to read the time this device serves from its RTC.
#define NTP_PORT 123

// Upstream time sync (only when the RTC has lost its time): join the [station]
// WiFi and query an NTP server, within these timeouts.
#define STA_CONNECT_TIMEOUT_MS 15000
#define NTP_SYNC_TIMEOUT_MS    10000

// A station that sends no frames for this many seconds is deauthed by the AP so
// the station list clears when a device leaves without a graceful disconnect.
// Long enough that normal background traffic keeps genuinely-present idle
// devices associated; a wrongly-dropped device just re-associates. Range 3..3600.
#define AP_INACTIVE_SEC 300

// Battery indicator settings live in config.ini ([battery]) since they depend on
// chemistry/cell count and wiring - see Config.h (BATTERY_ADC_PIN etc.).

char outStr[256];
TFT_eSPI tftDisplay = TFT_eSPI();
int fontHeight = 0;
int fontWidth = 0;
int displayHeight = 0;
int displayWidth = 0;
unsigned long lastUpdate = 0;
int textPosition[2] = {5, 0};
RTC_PCF8563 rtc;
bool rtcOk = false;  // true once the RTC is found; time display is skipped if false
WiFiUDP ntpUDP;      // NTP server socket (UDP port 123)
volatile bool stationListChanged = false;  // set by WiFi event -> refresh display now
//
// NTP epoch starts 1900-01-01; Unix epoch starts 1970-01-01.
//
static const uint32_t NTP_UNIX_OFFSET = 2208988800UL;
