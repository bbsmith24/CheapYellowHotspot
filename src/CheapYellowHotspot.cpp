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
  tftDisplay.drawString("Cheap Yellow Hotspot", textPosition[0], textPosition[1], GFXFF);
  textPosition[1] += fontHeight;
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

  // Start I2C on the CYD expansion pins BEFORE rtc.begin(). Otherwise RTClib's
  // internal Wire.begin() uses the ESP32 default SDA=21 (the backlight) - which
  // dims the display - and SCL=22, missing the RTC wired to 22/27. Doing it here
  // first means rtc.begin()'s own Wire.begin() is a no-op (bus already up).
  Wire.begin(I2C_SDA, I2C_SCL);

  // RTC is optional - the hotspot's main job is the AP, so a missing/failed RTC
  // must not halt the device. Log it and carry on without a clock.
  rtcOk = rtc.begin();
  if (!rtcOk)
  {
    #ifdef DEBUG_VERBOSE
    Serial.println("Couldn't find RTC - continuing without clock");
    #endif
  }
  else
  {
    if (rtc.lostPower())
    {
      // Fresh module / dead backup battery: seed the clock from the firmware
      // build time (compile time - may be a little stale, refine via a client
      // or NTP later). Only done when the time was lost, so normal reboots do
      // not reset the running clock.
      #ifdef DEBUG_VERBOSE
      Serial.println("RTC lost power/not initialized - setting to build time");
      #endif
      rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }
    else
    {
      #ifdef DEBUG_VERBOSE
      Serial.println("RTC OK");
      #endif
    }
    rtc.start();
  }

  // Start the NTP server so AP clients can sync time from this device.
  ntpUDP.begin(NTP_PORT);
  #ifdef DEBUG_VERBOSE
  Serial.print("NTP server listening on ");
  Serial.print(WiFi.softAPIP());
  Serial.print(" port ");
  Serial.println(NTP_PORT);
  #endif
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
void YamuraBanner()
{
  tftDisplay.setTextColor(TFT_BLACK, TFT_YELLOW);
  SetFont(9);
  int xPos = tftDisplay.width()/2;
  int yPos = tftDisplay.height() - fontHeight/2;
  tftDisplay.setTextDatum(BC_DATUM);
  tftDisplay.drawString("Cheap Yellow Hotspot",xPos, yPos, GFXFF);    // Print the font name onto the TFT screen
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
  textPosition[1] = initialDisplayY;
}
