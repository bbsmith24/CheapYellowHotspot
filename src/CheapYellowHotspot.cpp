/*
  YamuraLog WiFi Access Point
  If you can hotspot your device, use that. If not, you can create a hotspot with this for uploading files from 
  the logger to the device you view files on

  By: Brian Smith
  Yamura Motors LLC
  Date: August 2025
  License: This code is public domain but you buy me a beer if you use this and we meet someday (Beerware License).

  Hardware
  ESP32 WROOM-32D Devkit
  Hosyond 4" TFT/ST7796 SPI Module with SD card reader. Not using the card reader for this application.

  ------------------------------------------
  GND  -> - (AKA GND) - Green wire for me
  3.3V -> + (AKA 3V)  - Red wire for me
  IO22 -> d (AKA SDA) - Yellow wire for me
  IO27 -> c (AKA SCL) - Black wire for me

*/
#include <CheapYellowHotspot.h>


// AP credentials live in Config (AP_SSID / AP_PASSWORD), seeded with defaults
// and overridable from /config.ini on the SD card.

// forward declarations - required when built as a .cpp under PlatformIO
// (Arduino .ino auto-prototyping does not apply here), because setup()/loop()
// call these before they are defined.
void YamuraBanner();
void SetFont(int fontSize);
void RotateDisplay(int orientation);
void PrintStations();
void HandleNTP();
void OnWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info);
bool SyncRtcFromNtp(int y);
int  ReadBatteryMv();
int  BatteryPercent(int packMv);
void DrawBattery(int y);
//
//
//
void setup()
{
  // Serial output
  Serial.begin(115200);
  #ifdef DEBUG_VERBOSE
  delay(1000);
  Serial.println("Yamura Motors LLC ESP32 Hotspot");
  // set up tft display
  Serial.println("TFT Display pins");
  Serial.println("------------");
  Serial.print("MISO\t");
  Serial.println(TFT_MISO);
  Serial.print("MOSI\t");
  Serial.println(TFT_MOSI);
  Serial.print("SCK\t");
  Serial.println(TFT_SCLK);
  Serial.print("CS\t");
  Serial.println(TFT_CS);
  Serial.print("DC\t");
  Serial.println(TFT_DC);
  Serial.print("RST\t");
  Serial.println(TFT_RST);
  /**/
  Serial.println("\nTFT display init");
  #endif
  tftDisplay.init();
  #ifdef DEBUG_VERBOSE
  Serial.println("\nTFT invert display colors");
  #endif
  //tftDisplay.invertDisplay(true);  
  // 0 portrait pins down
  // 1 landscape pins right
  // 2 portrait pins up
  // 3 landscape pins left
  #ifdef DEBUG_VERBOSE
  Serial.println("\nTFT rotate display");
  #endif
  RotateDisplay(3);  
  displayWidth = tftDisplay.width();
  displayHeight = tftDisplay.height();
  #ifdef DEBUG_VERBOSE
  Serial.print("\nTFT screen size ");
  Serial.print(displayWidth);
  Serial.print("x");
  Serial.print(displayHeight);
  #endif
  textPosition[0] = 5;
  textPosition[1] = 0;
  #ifdef DEBUG_VERBOSE
  Serial.println("\nFill black");
  #endif
  tftDisplay.fillScreen(TFT_BLACK);
  YamuraBanner();
  SetFont(9);
  tftDisplay.setTextColor(TFT_WHITE, TFT_BLACK);
  //tftDisplay.drawString("Yamura CYH+", textPosition[0], textPosition[1], GFXFF);
  //textPosition[1] += fontHeight;
  // Load AP credentials from /config.ini on the SD card if present, overriding
  // the compiled defaults.
   if (SD.begin(SD_CS)) 
  {
    #ifdef DEBUG_VERBOSE
    Serial.println("SD card initialized");
    #endif
    LoadConfigFromSD("/config.ini");
  }
  else 
  {
    #ifdef DEBUG_VERBOSE
    Serial.println("SD card init failed - using default AP credentials");
    #endif
  }
  // ---- RTC init (before the AP, so we can briefly use station mode to sync) ----
  // Start I2C on the CYD expansion pins BEFORE rtc.begin() - otherwise RTClib's
  // internal Wire.begin() uses the ESP32 default SDA=21 (the backlight, which
  // dims) and SCL=22, missing the RTC on 22/27.
  Wire.begin(I2C_SDA, I2C_SCL);

  // RTC is optional - a missing/failed RTC must not halt the device.
  rtcOk = rtc.begin();
  if (!rtcOk)
  {
    #ifdef DEBUG_VERBOSE
    Serial.println("Couldn't find RTC - continuing without clock");
    #endif
    tftDisplay.drawString("Couldn't find RTC - continuing without clock", textPosition[0], textPosition[1], GFXFF);
    textPosition[1] += fontHeight;

  }
  else
  {
    if (rtc.lostPower())
    {
      // RTC lost its time (fresh module / dead battery). Try to get real time
      // from an internet NTP server over the [station] WiFi; fall back to the
      // firmware build time if that isn't available/configured.
      Serial.println("RTC lost power - setting time");
      if (!SyncRtcFromNtp(textPosition[1]))
      {
        Serial.println("Time sync unavailable - using build time");
        rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
        tftDisplay.drawString("Time sync unavailable - using build time", textPosition[0], textPosition[1], GFXFF);
        textPosition[1] += fontHeight;
      }
    }
    else
    {
      #ifdef DEBUG_VERBOSE
      Serial.println("RTC OK");
      #endif
    }
    rtc.start();
  }

  #ifdef DEBUG_VERBOSE
  Serial.println("Configuring WiFi access point...");
  #endif

  // You can remove the password parameter if you want the AP to be open.
  // a valid password must have more than 7 characters
  WiFi.onEvent(OnWiFiEvent);  // station connect/disconnect -> instant list refresh
  if (!WiFi.softAP(AP_SSID, AP_PASSWORD))
  {
    log_e("Soft AP creation failed.");
    while (1);
  }
  #ifdef DEBUG_VERBOSE
  Serial.printf("AP SSID=>%s<= PASS=>%s<=\n", AP_SSID, AP_PASSWORD);
  #endif

  // Keep the AP radio fully active (no modem sleep) so it forwards sustained
  // client-to-client transfers (e.g. logger -> FTP host) more reliably.
  WiFi.setSleep(false);

  // Deauth stations that go silent (out of range / powered off) after this long
  // so the station list clears even without a graceful disconnect.
  esp_wifi_set_inactive_time(WIFI_IF_AP, AP_INACTIVE_SEC);

  // Reserve 192.168.4.2 for a fixed-IP FTP server by starting the DHCP pool at
  // .3. softAP already started the DHCP server (default .2 start), so stop it,
  // set the lease range, and restart. Give the FTP server a static 192.168.4.2
  // on its own WiFi settings; loggers/phones get .3 and up.
  esp_netif_t* apNetif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
  if (apNetif)
  {
    // The pool range must be <= DHCPS_MAX_LEASE (100) or the option is rejected
    // and the default .2 start silently remains. .3-.100 is plenty (only 8
    // concurrent leases are tracked anyway).
    dhcps_lease_t lease;
    lease.enable = true;
    lease.start_ip.addr = (uint32_t)IPAddress(192, 168, 4, 3);
    lease.end_ip.addr   = (uint32_t)IPAddress(192, 168, 4, 100);
    esp_err_t eStop = esp_netif_dhcps_stop(apNetif);
    esp_err_t eOpt  = esp_netif_dhcps_option(apNetif, ESP_NETIF_OP_SET,
                                             ESP_NETIF_REQUESTED_IP_ADDRESS,
                                             &lease, sizeof(lease));
    esp_err_t eStart = esp_netif_dhcps_start(apNetif);
    Serial.printf("DHCP pool .3-.100 (.2 reserved): stop=%d option=%d start=%d\n",
                  eStop, eOpt, eStart);
  }
  else
  {
    Serial.println("DHCP: AP netif not found - pool unchanged");
  }

  IPAddress myIP = WiFi.softAPIP();
  #ifdef DEBUG_VERBOSE
  Serial.print("AP IP address: ");
  Serial.println(myIP);
  Serial.print("Credentials ");
  Serial.print(AP_SSID);
  Serial.print(" ");
  Serial.println(AP_PASSWORD);
  #endif
  
  sprintf(outStr, "SSID %s PASS %s", AP_SSID, AP_PASSWORD);
  tftDisplay.drawString(outStr, textPosition[0], textPosition[1], GFXFF);
  textPosition[1] += fontHeight;

  // Start the NTP server so AP clients can sync time from this device.
  ntpUDP.begin(NTP_PORT);
  #ifdef DEBUG_VERBOSE
  Serial.print("NTP server listening on ");
  Serial.print(WiFi.softAPIP());
  Serial.print(" port ");
  Serial.println(NTP_PORT);
  #endif
  delay(2000);
}
//
//
//
void loop()
{
  HandleNTP();  // answer NTP requests promptly, every loop
  // Refresh once a second, or immediately when a station connects/disconnects.
  if(stationListChanged || millis() - lastUpdate > 1000)
  {
    stationListChanged = false;
    lastUpdate = millis();
    PrintStations();
  }
}
//
// WiFi AP event handler. Runs in the WiFi task, so it only flags the main loop
// to refresh (no TFT access here). Fires on graceful connect/disconnect and on
// the inactivity-timeout deauth of a station that left silently.
//
void OnWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info)
{
  switch (event)
  {
    case ARDUINO_EVENT_WIFI_AP_STACONNECTED:
      #ifdef DEBUG_VERBOSE
      Serial.println("AP station connected");
      #endif
      stationListChanged = true;
      break;
    case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED:
      #ifdef DEBUG_VERBOSE
      Serial.println("AP station disconnected");
      #endif
      stationListChanged = true;
      break;
    default:
      break;
  }
}
//
// write a 32-bit seconds value as an NTP 64-bit timestamp (seconds + fraction),
// big-endian, fraction left zero (RTC resolution is 1 second)
//
static void WriteNtpTimestamp(uint8_t* p, uint32_t seconds)
{
  p[0] = (seconds >> 24) & 0xFF;
  p[1] = (seconds >> 16) & 0xFF;
  p[2] = (seconds >>  8) & 0xFF;
  p[3] =  seconds        & 0xFF;
  p[4] = p[5] = p[6] = p[7] = 0;  // fractional seconds
}
//
// Minimal SNTP server: reply to each client request with the RTC time.
// The RTC time is served as-is (treat it as UTC); accuracy is ~1 second.
//
void HandleNTP()
{
  int size = ntpUDP.parsePacket();
  if (size <= 0)
  {
    return;
  }
  #ifdef DEBUG_VERBOSE
  Serial.print("NTP request ");
  Serial.print(size);
  Serial.println(" bytes");
  #endif
  uint8_t buf[48];
  int n = ntpUDP.read(buf, sizeof(buf));
  if (n < 48)
  {
    #ifdef DEBUG_VERBOSE
    Serial.print("Invalid NTP request ");
    Serial.print(n);
    Serial.println(" bytes (should be 48)- return");
    #endif
    return;  // not a valid NTP request
  }

  // Client's transmit timestamp -> our originate timestamp (bytes 24..31)
  uint8_t originate[8];
  memcpy(originate, &buf[40], 8);

  // Current time from the RTC in NTP seconds. The RTC holds LOCAL time; NTP
  // serves UTC, and local = UTC + offset, so UTC = local - offset.
  uint32_t ntpSeconds = NTP_UNIX_OFFSET;
  if (rtcOk)
  {
    long utcUnix = (long)rtc.now().unixtime() - UTC_OFFSET_SECONDS;
    ntpSeconds += (uint32_t)utcUnix;
  }
  #ifdef DEBUG_VERBOSE
  Serial.print("NTP seconds ");
  Serial.println(ntpSeconds);
  #endif  
  
  memset(buf, 0, sizeof(buf));
  buf[0] = 0x24;   // LI=0, VN=4, Mode=4 (server)
  buf[1] = 1;      // stratum 1 (primary reference - we have an RTC)
  buf[2] = 6;      // poll interval (2^6 = 64 s)
  buf[3] = 0;      // precision ~ 1 s (log2 seconds)
  // root delay (4..7) and root dispersion (8..11) left 0
  buf[12] = 'L'; buf[13] = 'O'; buf[14] = 'C'; buf[15] = 'L';  // reference id
  WriteNtpTimestamp(&buf[16], ntpSeconds);   // reference timestamp
  memcpy(&buf[24], originate, 8);            // originate timestamp (echo)
  WriteNtpTimestamp(&buf[32], ntpSeconds);   // receive timestamp
  WriteNtpTimestamp(&buf[40], ntpSeconds);   // transmit timestamp

  ntpUDP.beginPacket(ntpUDP.remoteIP(), ntpUDP.remotePort());
  ntpUDP.write(buf, sizeof(buf));
  ntpUDP.endPacket();
}
//
// One-time RTC time bootstrap: join the upstream [station] WiFi, get UTC from an
// internet NTP server, and set the RTC to LOCAL time (RTC holds local, so pass
// UTC_OFFSET_SECONDS as the SNTP offset). Called only when the RTC lost its time,
// before the AP comes up. Draws a one-line status at y. Returns true if set.
//
bool SyncRtcFromNtp(int y)
{
  if (STA_SSID[0] == '\0')
  {
    Serial.println("Time sync: no [station] WiFi configured");
    return false;
  }

  tftDisplay.fillRect(0, y, tftDisplay.width(), fontHeight + 2, TFT_BLACK);
  tftDisplay.drawString("Time sync: WiFi...", 0, y, GFXFF);
  Serial.print("Time sync: connecting to ");
  Serial.println(STA_SSID);

  #ifdef DEBUG_VERBOSE
  Serial.printf("Time sync: WiFi SSID=>%s<= PASS=>%s<= \n", STA_SSID, STA_PASSWORD);
  #endif
  WiFi.mode(WIFI_STA);
  WiFi.begin(STA_SSID, STA_PASSWORD);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < STA_CONNECT_TIMEOUT_MS)
  {
    delay(250);
  }

  bool ok = false;
  if (WiFi.status() == WL_CONNECTED)
  {
    Serial.print("Time sync: connected, IP ");
    Serial.println(WiFi.localIP());
    tftDisplay.fillRect(0, y, tftDisplay.width(), fontHeight + 2, TFT_BLACK);
    tftDisplay.drawString("Time sync: NTP...", 0, y, GFXFF);
    y += fontHeight;
    // gmtOffset = local offset so getLocalTime() returns local time for the RTC.
    configTime(UTC_OFFSET_SECONDS, 0, NTP_SERVER_HOST);
    struct tm tm;
    if (getLocalTime(&tm, NTP_SYNC_TIMEOUT_MS))
    {
      rtc.adjust(DateTime((uint16_t)(tm.tm_year + 1900), (uint8_t)(tm.tm_mon + 1),
                          (uint8_t)tm.tm_mday, (uint8_t)tm.tm_hour,
                          (uint8_t)tm.tm_min, (uint8_t)tm.tm_sec));
      sprintf(outStr, "Time sync: RTC set %04d-%02d-%02d %02d:%02d:%02d local",
              tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
              tm.tm_hour, tm.tm_min, tm.tm_sec);
      Serial.printf(outStr);
      tftDisplay.drawString(outStr, 0, y, GFXFF);
      y += fontHeight;
      ok = true;
    }
    else
    {
      Serial.println("Time sync: NTP query timed out");
      tftDisplay.drawString("Time sync: NTP query timed out", 0, y, GFXFF);
      y += fontHeight;
    }
  }
  else
  {
    Serial.println("Time sync: WiFi connect failed");
    tftDisplay.drawString("Time sync: WiFi connect failed", 0, y, GFXFF);
    y += fontHeight;
  }

  tftDisplay.fillRect(0, y, tftDisplay.width(), fontHeight + 2, TFT_BLACK);
  tftDisplay.drawString(ok ? "Time sync: OK" : "Time sync: failed", 0, y, GFXFF);
  y += fontHeight;
  delay(2000);
  // Drop the station link and switch to AP mode for normal operation.
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);
  tftDisplay.fillScreen(TFT_BLACK);
  YamuraBanner();
  SetFont(9);
  tftDisplay.setTextColor(TFT_WHITE, TFT_BLACK);  
  return ok;
}
//
// Averaged, calibrated WHOLE-PACK millivolts from the ADC (after the divider).
//
int ReadBatteryMv()
{
  uint32_t mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(BATTERY_ADC_PIN);
  return (int)((mv / 8.0f) * BATTERY_DIVIDER + 0.5f);
}
//
// Map pack millivolts to charge percent using the configured empty/full range.
// 0..100.
//
int BatteryPercent(int packMv)
{
  int range = BATTERY_FULL_MV - BATTERY_EMPTY_MV;
  int pct = (range > 0) ? (int)((packMv - BATTERY_EMPTY_MV) * 100.0f / range + 0.5f) : 0;
  if (pct < 0)   pct = 0;
  if (pct > 100) pct = 100;
  return pct;
}
//
// Draw "<v>V <pct>% [icon]" centered horizontally on row 'y' (black background).
// Called from PrintStations on the empty row just below the station list.
// No-op unless a battery ADC pin is configured in config.ini.
//
void DrawBattery(int y)
{
  #ifdef DEBUG_VERBOSE
  Serial.printf("Battery ADC pin %d\n", BATTERY_ADC_PIN);
  #endif
  if (BATTERY_ADC_PIN < 0) return;
  int packMv = ReadBatteryMv();
  int pct    = BatteryPercent(packMv);
  #ifdef DEBUG_VERBOSE
  Serial.printf("Battery %d mV -> %d%%\n", packMv, pct);
  #endif
  const int w = 30, h = 14, gap = 6;

  sprintf(outStr, "%.2fV %d%%", packMv / 1000.0f, pct);
  int txtW   = tftDisplay.textWidth(outStr, GFXFF);
  int groupW = txtW + gap + w + 2;                 // % text + gap + icon + nub
  int groupX = (tftDisplay.width() - groupW) / 2;  // left edge of the group
  int xIcon  = groupX + txtW + gap;                // left edge of icon body
  int rowH   = (fontHeight > h + 2) ? fontHeight : h + 2;
  int yIcon  = y + (rowH - h) / 2;                 // vertically center icon in the row

  // clear the whole row band so a narrower % (e.g. 7% after 100%) leaves no residue
  tftDisplay.fillRect(0, y, tftDisplay.width(), rowH, TFT_BLACK);

  // percentage text, left-aligned at the group start
  tftDisplay.setTextColor(TFT_WHITE, TFT_BLACK);
  tftDisplay.setTextDatum(TL_DATUM);
  tftDisplay.drawString(outStr, groupX, y + (rowH - fontHeight) / 2, GFXFF);

  // icon outline + terminal nub
  tftDisplay.drawRect(xIcon, yIcon, w, h, TFT_WHITE);
  tftDisplay.fillRect(xIcon + w, yIcon + 4, 2, h - 8, TFT_WHITE);
  // proportional fill (red <=20%, yellow <=50%, else green)
  int fillW = (w - 4) * pct / 100;
  uint16_t col = (pct <= 20) ? TFT_RED : (pct <= 50 ? TFT_YELLOW : TFT_GREEN);
  if (fillW > 0) tftDisplay.fillRect(xIcon + 2, yIcon + 2, fillW, h - 4, col);
}
//
//
//
void YamuraBanner()
{
  tftDisplay.setTextColor(TFT_BLACK, TFT_YELLOW);
  SetFont(9);
  int xPos = tftDisplay.width()/2;
  int yPos = tftDisplay.height() - fontHeight/2;
  tftDisplay.setTextDatum(BC_DATUM);
  tftDisplay.drawString("Yamura CYH+",xPos, yPos, GFXFF);    // Print the font name onto the TFT screen
  tftDisplay.setTextDatum(TL_DATUM);
}
//
// set font for TFT display, update fontHeight used for vertical stepdown by line
//
void SetFont(int fontSize)
{
  switch(fontSize)
  {
    case 9:
      tftDisplay.setFreeFont(FSS9);
      break;
    case 12:
      tftDisplay.setFreeFont(FSS12);
      break;
    case 18:
      tftDisplay.setFreeFont(FSS18);
      break;
    case 24:
      tftDisplay.setFreeFont(FSS24); // was FSS18
      break;
    default:
      tftDisplay.setFreeFont(FSS12);
      break;
  }
  tftDisplay.setTextDatum(TL_DATUM);
  fontHeight = tftDisplay.fontHeight(GFXFF);
  fontWidth = tftDisplay.textWidth("X");
}
//
// rotate display for right or left hand use
//
void RotateDisplay(int orientation)
{
  tftDisplay.setRotation(orientation == 0 ? 1 : 3);
  tftDisplay.fillScreen(TFT_BLACK);
}
//
//
//
void PrintStations()
{
  if (rtcOk)
  {
    DateTime now = rtc.now();
    sprintf(outStr, "%02d/%02d/%02d %02d:%02d:%02d    ", now.month(), now.day(), now.year(), now.hour(), now.minute(), now.second());
  }
  else
  {
    sprintf(outStr, "no RTC");
  }

  wifi_sta_list_t stationList;
  esp_wifi_ap_get_sta_list(&stationList);
  // pair the MAC-level station list with the DHCP-assigned IP addresses
  tcpip_adapter_sta_list_t adapterList;
  tcpip_adapter_get_sta_list(&stationList, &adapterList);
  #ifdef DEBUG_VERBOSE
  Serial.print(stationList.num);
  Serial.println(" connected stations");
  #endif
  int initialDisplayY = textPosition[1];
  tftDisplay.setTextColor(TFT_WHITE, TFT_BLACK);
  #ifdef DEBUG_VERBOSE
  Serial.println(outStr);
  #endif
  tftDisplay.drawString(outStr, textPosition[0], textPosition[1], GFXFF);
  textPosition[1] += fontHeight;

  for(int i = 0; i < 6; i++) 
  {
    if(i < stationList.num)
    {

      wifi_sta_info_t station = stationList.sta[i];
      uint32_t ipAddr = adapterList.sta[i].ip.addr;
      if (ipAddr == 0)
      {
        // No DHCP lease -> a statically-configured device (e.g. the fixed-IP
        // FTP server on 192.168.4.2); DHCP can't report its address.
        sprintf(outStr, "IP 192.168.4.2 (static) %ddBm               ", (int)station.rssi);
      }
      else
      {
        IPAddress ip(ipAddr);
        sprintf(outStr, "IP %s %ddBm                    ", ip.toString().c_str(),
          (int)station.rssi
        );
      }
      #ifdef DEBUG_VERBOSE
      Serial.println(outStr);
      #endif
    }
    else
    {
      sprintf(outStr, " -                                                   ");
    }
    tftDisplay.drawString(outStr, textPosition[0], textPosition[1], GFXFF);
    textPosition[1] += fontHeight;
  }
  // textPosition[1] now sits on the empty row just below the last station entry
  DrawBattery(textPosition[1]);  // centered battery indicator, row below the list
  textPosition[1] = initialDisplayY;
}
