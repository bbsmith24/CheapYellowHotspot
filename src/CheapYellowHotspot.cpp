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
//
//
//
void setup()
{
  // Serial output
  Serial.begin(115200);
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
  tftDisplay.init();
  Serial.println("\nTFT invert display colors");
  //tftDisplay.invertDisplay(true);  
  // 0 portrait pins down
  // 1 landscape pins right
  // 2 portrait pins up
  // 3 landscape pins left
  Serial.println("\nTFT rotate display");
  RotateDisplay(3);  
  displayWidth = tftDisplay.width();
  displayHeight = tftDisplay.height();
  Serial.print("\nTFT screen size ");
  Serial.print(displayWidth);
  Serial.print("x");
  Serial.print(displayHeight);
  textPosition[0] = 5;
  textPosition[1] = 0;
  Serial.println("\nFill black");
  tftDisplay.fillScreen(TFT_BLACK);
  YamuraBanner();
  SetFont(9);
  tftDisplay.setTextColor(TFT_WHITE, TFT_BLACK);
  tftDisplay.drawString("Cheap Yellow Hotspot", textPosition[0], textPosition[1], GFXFF);
  textPosition[1] += fontHeight;
  /**/
  Serial.begin(115200);
  Serial.println();

  // Load AP credentials from /config.ini on the SD card if present, overriding
  // the compiled defaults.
   if (SD.begin(SD_CS)) 
  {
    Serial.println("SD card initialized");
    LoadConfigFromSD("/config.ini");
  }
  else 
  {
    Serial.println("SD card init failed - using default AP credentials");
  }
 
  Serial.println("Configuring WiFi access point...");

  // You can remove the password parameter if you want the AP to be open.
  // a valid password must have more than 7 characters
  if (!WiFi.softAP(AP_SSID, AP_PASSWORD)) 
  {
    log_e("Soft AP creation failed.");
    while (1);
  }
  IPAddress myIP = WiFi.softAPIP();
  Serial.print("AP IP address: ");
  Serial.println(myIP);
  Serial.print("Credentials ");
  Serial.print(AP_SSID);
  Serial.print(" ");
  Serial.println(AP_PASSWORD);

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
    Serial.println("Couldn't find RTC - continuing without clock");
  }
  else
  {
    if (rtc.lostPower())
    {
      // Fresh module / dead backup battery: seed the clock from the firmware
      // build time (compile time - may be a little stale, refine via a client
      // or NTP later). Only done when the time was lost, so normal reboots do
      // not reset the running clock.
      Serial.println("RTC not initialized - setting to build time");
      rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }
    else
    {
      Serial.println("RTC OK");
    }
    rtc.start();
  }

  // Start the NTP server so AP clients can sync time from this device.
  ntpUDP.begin(NTP_PORT);
  Serial.print("NTP server listening on ");
  Serial.print(WiFi.softAPIP());
  Serial.print(" port ");
  Serial.println(NTP_PORT);
}
//
//
//
void loop()
{
  HandleNTP();  // answer NTP requests promptly, every loop
  if(millis() - lastUpdate > 1000)
  {
    lastUpdate = millis();
    PrintStations();
  }
}
//
// NTP epoch starts 1900-01-01; Unix epoch starts 1970-01-01.
//
static const uint32_t NTP_UNIX_OFFSET = 2208988800UL;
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

  uint8_t buf[48];
  int n = ntpUDP.read(buf, sizeof(buf));
  if (n < 48)
  {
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
void PrintStations()
{
  char outStr[256];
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
  Serial.print(stationList.num);
  Serial.println(" connected stations");
  int initialDisplayY = textPosition[1];
  tftDisplay.setTextColor(TFT_WHITE, TFT_BLACK);
  Serial.println(outStr);
  tftDisplay.drawString(outStr, textPosition[0], textPosition[1], GFXFF);
  textPosition[1] += fontHeight;

  for(int i = 0; i < 6; i++) 
  {
    if(i < stationList.num)
    {

      wifi_sta_info_t station = stationList.sta[i];
      IPAddress ip(adapterList.sta[i].ip.addr);
      sprintf(outStr, "IP %s %ddBm", ip.toString().c_str(),
        (int)station.rssi
      );
    }
    else
    {
      sprintf(outStr, " -                                                   ");
    }
    Serial.println(outStr);
    tftDisplay.drawString(outStr, textPosition[0], textPosition[1], GFXFF);
    textPosition[1] += fontHeight;
  }
  textPosition[1] = initialDisplayY;
}
