#include "Config.h"
#include <SD.h>

// AP credentials, seeded with defaults. A /config.ini [wifi] section on the SD
// card overrides these at boot (see LoadConfigFromSD).
char AP_SSID[CFG_STR_LEN]     = "YamuraLog";
char AP_PASSWORD[CFG_STR_LEN] = "PeteAron";
long UTC_OFFSET_SECONDS       = 0;

char STA_SSID[CFG_STR_LEN]        = "";
char STA_PASSWORD[CFG_STR_LEN]    = "";
char NTP_SERVER_HOST[CFG_STR_LEN] = "pool.ntp.org";

int   BATTERY_ADC_PIN  = -1;      // disabled until configured
float BATTERY_DIVIDER  = 2.5f;   // 150K/100K divider
int   BATTERY_FULL_MV  = 6000;   // 4xAA alkaline full
int   BATTERY_EMPTY_MV = 4400;   // AMS1117 LDO brownout (~3.3V + 1.1V dropout)

static void copyVal(char* dest, size_t destLen, const String& val)
{
    strncpy(dest, val.c_str(), destLen - 1);
    dest[destLen - 1] = '\0';
}

// Apply one trimmed, non-comment line. 'section' is the current [section] name
// (lowercased); it is updated in place when the line is a section header.
static void ApplyConfigLine(const String& line, char* section, size_t sectionLen)
{
    if (line.length() == 0 || line[0] == '#' || line[0] == ';')
    {
        return;
    }

    if (line[0] == '[' && line.endsWith("]"))
    {
        String s = line.substring(1, line.length() - 1);
        s.trim();
        s.toLowerCase();
        strncpy(section, s.c_str(), sectionLen - 1);
        section[sectionLen - 1] = '\0';
        return;
    }

    int eq = line.indexOf('=');
    if (eq <= 0)
    {
        return;
    }
    String key = line.substring(0, eq);
    String val = line.substring(eq + 1);
    key.trim();
    key.toLowerCase();
    val.trim();

    if (strcmp(section, "wifi") == 0)
    {
        if (key == "ssid")          
        {
            copyVal(AP_SSID, CFG_STR_LEN, val);
            #ifdef DEBUG_VERBOSE
            Serial.printf("Config: AP SSID=%s\n", AP_SSID);
            #endif
        }
        else if (key == "password") 
        {
            copyVal(AP_PASSWORD, CFG_STR_LEN, val);
            #ifdef DEBUG_VERBOSE
            Serial.printf("Config: AP Password=%s\n", AP_PASSWORD);
            #endif
        }
    }
    else if (strcmp(section, "time") == 0)
    {
        // utc_offset is in hours (may be fractional, e.g. 5.5); store as seconds
        if (key == "utc_offset")       UTC_OFFSET_SECONDS = (long)(val.toFloat() * 3600.0);
        else if (key == "ntp_server")  copyVal(NTP_SERVER_HOST, CFG_STR_LEN, val);
    }
    else if (strcmp(section, "station") == 0)
    {
        if (key == "ssid") 
        {
          copyVal(STA_SSID, CFG_STR_LEN, val);
          #ifdef DEBUG_VERBOSE
          Serial.printf("Config: station SSID=%s\n", STA_SSID);
          #endif
        }
        else if (key == "password") 
        { 
            copyVal(STA_PASSWORD, CFG_STR_LEN, val);
            #ifdef DEBUG_VERBOSE
            Serial.printf("Config: station Password=%s\n", STA_PASSWORD);
            #endif
        }
    }
    else if (strcmp(section, "battery") == 0)
    {
        #ifdef DEBUG_VERBOSE
        Serial.printf("Config: battery %s=%s\n", key.c_str(), val.c_str());
        #endif
        if (key == "adc_pin")       BATTERY_ADC_PIN  = val.toInt();
        else if (key == "divider")  BATTERY_DIVIDER  = val.toFloat();
        else if (key == "full_mv")  BATTERY_FULL_MV  = val.toInt();
        else if (key == "empty_mv") BATTERY_EMPTY_MV = val.toInt();
    }
    // Other sections (e.g. [ftp], [drivers]) are ignored here.
}

bool LoadConfigFromSD(const char* path)
{
    if (!path || !SD.exists(path))
    {
        Serial.print("Config: no ");
        Serial.print(path ? path : "(null)");
        Serial.println(" - using default AP credentials");
        return false;
    }

    File f = SD.open(path, FILE_READ);
    if (!f)
    {
        Serial.print("Config: could not open ");
        Serial.println(path);
        return false;
    }

    char section[16] = "";
    String line;
    bool eof = false;
    while (!eof)
    {
        int c = f.read();
        if (c < 0) eof = true;
        if (c == '\n' || eof)
        {
            line.trim();
            ApplyConfigLine(line, section, sizeof(section));
            line = "";
        }
        else if (c != '\r')
        {
            line += (char)c;
        }
    }
    f.close();

    Serial.print("Config: loaded ");
    Serial.print(path);
    Serial.print(" (AP SSID=");
    Serial.print(AP_SSID);
    Serial.print(", UTC offset=");
    Serial.print(UTC_OFFSET_SECONDS / 3600.0);
    Serial.println("h)");
    return true;
}
