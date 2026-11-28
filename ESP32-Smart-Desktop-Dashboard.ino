// ESP32 Smart Desktop Dashboard
#include <WiFi.h>
#include <SPI.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <TFT_eSPI.h>
#include <time.h>

// ================= 1. WI-FI, LOCATION & INDIA CALIBRATION ==
const char* WIFI_SSID     = "";
const char* WIFI_PASSWORD = ""; // Keep "" for open Wi-Fi without password
const char* CITY          = "Chandigarh,IN";

// Chandigarh Coordinates for Astronomical Solar & Lunar Calculations
const float CHANDIGARH_LAT = 30.7333f;
const float CHANDIGARH_LON = 76.7794f;

// India Bullion Multipliers (Import Duty + 3% GST + Local Sarafa Spread over Spot)
const float GOLD_INDIA_MULTIPLIER   = 1.188f; // 24K Gold (10g)
const float SILVER_INDIA_MULTIPLIER = 1.425f; // Silver (1kg)

// ================= 2. API KEYS & ENDPOINTS =================
const char* WEATHER_API_KEY       = "31d65914e6bea3b403bfa013470354b9";
const char* CHD_FUEL_PRIMARY_URL  = "https://www.fuelpricetoday.in/chandigarh/";
const char* CHD_PETROL_BACKUP_URL = "https://www.ndtv.com/fuel-prices/petrol-price-in-chandigarh-city";
const char* CHD_DIESEL_BACKUP_URL = "https://www.ndtv.com/fuel-prices/diesel-price-in-chandigarh-city";
const char* CHD_LPG_URL           = "https://www.goodreturns.in/lpg-price-in-chandigarh.html";

// Keyless Daily Tech Updates RSS Feeds
const char* TECH_NEWS_PRIMARY_URL = "https://news.google.com/rss/headlines/section/topic/TECHNOLOGY?hl=en-IN&gl=IN&ceid=IN:en";
const char* TECH_NEWS_BACKUP_URL  = "https://techcrunch.com/feed/";

const char* CRYPTO_LIVE_URL  = "https://min-api.cryptocompare.com/data/pricemulti?fsyms=BTC,ETH&tsyms=USD";
const char* COINBASE_BTC_URL = "https://api.coinbase.com/v2/prices/BTC-USD/spot";
const char* COINBASE_ETH_URL = "https://api.coinbase.com/v2/prices/ETH-USD/spot";

// ================= 3. DISPLAY & TOUCH CS PINS ==============
#define TFT_CS_PIN   15
#define TOUCH_CS_PIN 21

TFT_eSPI tft = TFT_eSPI();
portMUX_TYPE dataMux = portMUX_INITIALIZER_UNLOCKED;

// ================= 4. CUSTOM RGB565 COLOR PALETTE ==========
#define BG_DARK       0x0841
#define HEADER_BG     0x08E3
#define CARD_BG       0x10A3
#define CARD_BORDER   0x2966
#define TEXT_MUTED    0x8C71
#define ACCENT_CYAN   0x2F7E
#define ACCENT_GREEN  0x2FE9
#define ACCENT_RED    0xF986
#define LIVE_RED_ON   0xF800
#define LIVE_RED_OFF  0x4000
#define ACCENT_BLUE   0x3D5F
#define ACCENT_ORANGE 0xFD20
#define ACCENT_ETH    0x7B9F
#define ACCENT_GOLD   0xFEA0
#define ACCENT_SILVER 0xCE79
#define MOON_LIT      0xFFFA
#define MOON_CRATER   0xD69A
#define MOON_DARK     0x18E4

// ================= 5. TIMERS ===============================
const unsigned long BLINK_INTERVAL_MS    = 500UL;
const unsigned long CLOCK_INTERVAL_MS    = 1000UL;
const unsigned long MARKET_POLL_INTERVAL = 5000UL;
const unsigned long DAILY_POLL_INTERVAL  = 24UL * 60UL * 60UL * 1000UL;
const unsigned long WEATHER_INTERVAL     = 30UL * 60UL * 1000UL;
const unsigned long TOUCH_DEBOUNCE_MS    = 320UL;
const long GMT_OFFSET_SEC                = 19800; // IST = UTC + 5:30

unsigned long lastBlinkTick = 0;
unsigned long lastClockTick = 0;
unsigned long lastTouchTime = 0;
bool redDotState            = true;

volatile bool marketDataUpdated  = false;
volatile bool dailyDataUpdated   = false;
volatile bool weatherDataUpdated = false;
volatile bool techUpdatesUpdated = false;

// ================= 6. PAGES & SHARED LIVE DATA =============
// 0: Market Pulse, 1: 1-Month Charts, 2: Analog Clock, 3: Big Tech,
// 4: 4-Day Forecast, 5: Astronomy, 6: Chandigarh Fuel, 7: Daily Tech Updates
const int TOTAL_PAGES = 8;
volatile int currentPage = 0;

float tempC        = 0.0f;
int humidity       = 0;
String weatherDesc = "Clear";

struct ForecastDay {
  String dayName;
  String dateStr;
  String cond;
  float minTemp;
  float maxTemp;
  int humidity;
  bool valid;
};
ForecastDay forecastDays[4];

float niftyPrice      = 0.0f;
float niftyChangePct  = 0.0f;
float sensexPrice     = 0.0f;
float sensexChangePct = 0.0f;

float usdToInr     = 0.0f;
float usdToKrw     = 1385.0f;
float btcUsd       = 0.0f;
float ethUsd       = 0.0f;
float btcInr       = 0.0f;
float ethInr       = 0.0f;
float goldInr10g   = 0.0f;
float silverInr1kg = 0.0f;

float petrolInr      = 101.54f;
float dieselInr      = 89.47f;
float cngInr         = 99.00f;
float lpgInr         = 951.50f;
bool fuelLiveSynced  = false;
float brentUsd       = 0.0f;
float brentChangePct = 0.0f;
float brentInr       = 0.0f;

// Daily Tech Updates (Top 4 Headlines)
struct TechUpdateItem {
  String headline;
  String publisher;
  String dateLabel;
  bool valid;
};
TechUpdateItem techUpdates[4];
String techStatusMsg = "Syncing daily tech updates...";

const int CHART_LEN = 32;
float btcMonthChart[CHART_LEN];
float goldMonthChart[CHART_LEN];
float niftyMonthChart[CHART_LEN];
int btcMonthCount   = 0;
int goldMonthCount  = 0;
int niftyMonthCount = 0;

struct CompanyQuote {
  const char* name;
  const char* yahooSym;
  float sharesOutBillions;
  bool isKrwStock;
  uint16_t accentCol;
  float sharePrice;
  float marketCapBillions;
  float changePct;
  bool valid;
};

CompanyQuote bigCompanies[7] = {
  {"NVIDIA",    "NVDA",      23.85f, false, ACCENT_GREEN,  0.0f, 0.0f, 0.0f, false},
  {"APPLE",     "AAPL",      14.57f, false, ACCENT_SILVER, 0.0f, 0.0f, 0.0f, false},
  {"MICROSOFT", "MSFT",       7.46f, false, ACCENT_BLUE,   0.0f, 0.0f, 0.0f, false},
  {"GOOGLE",    "GOOGL",     12.36f, false, ACCENT_GOLD,   0.0f, 0.0f, 0.0f, false},
  {"TESLA",     "TSLA",       3.98f, false, ACCENT_RED,    0.0f, 0.0f, 0.0f, false},
  {"SAMSUNG",   "005930.KS",  6.81f, true,  ACCENT_CYAN,   0.0f, 0.0f, 0.0f, false},
  {"AMAZON",    "AMZN",      10.82f, false, ACCENT_ORANGE, 0.0f, 0.0f, 0.0f, false}
};

const int CLK_CX = 160;
const int CLK_CY = 120;
const int CLK_R  = 113;
float prevSecAngle  = -999.0f;
float prevMinAngle  = -999.0f;
float prevHourAngle = -999.0f;
int lastAstroMinute = -1;

// ================= HTTP/1.1 CHUNKED STREAM DECODER =========
class HttpBodyStream : public Stream {
private:
  WiFiClient* _s;
  bool _chunked;
  size_t _chunkRem;
  bool _eof;

  bool readNextChunkSize() {
    String line = "";
    unsigned long t0 = millis();
    while (millis() - t0 < 5000) {
      if (_s->available()) {
        char c = (char)_s->read();
        if (c == '\n') {
          line.trim();
          if (line.length() == 0) continue;
          int semi = line.indexOf(';');
          if (semi >= 0) line = line.substring(0, semi);
          _chunkRem = (size_t)strtoul(line.c_str(), nullptr, 16);
          if (_chunkRem == 0) _eof = true;
          return !_eof;
        } else if (c != '\r' && line.length() < 24) {
          line += c;
        }
      } else if (!_s->connected()) {
        _eof = true;
        return false;
      } else {
        vTaskDelay(pdMS_TO_TICKS(1));
      }
    }
    _eof = true;
    return false;
  }

public:
  HttpBodyStream(WiFiClient* s, bool chunked)
    : _s(s), _chunked(chunked), _chunkRem(0), _eof(false) {}

  int available() override {
    if (_eof) return 0;
    if (!_chunked) return _s->available();
    if (_chunkRem == 0 && !readNextChunkSize()) return 0;
    int av = _s->available();
    return (av > (int)_chunkRem) ? (int)_chunkRem : av;
  }

  int read() override {
    if (_eof) return -1;
    if (!_chunked) return _s->read();
    if (_chunkRem == 0 && !readNextChunkSize()) return -1;
    unsigned long t0 = millis();
    while (!_s->available()) {
      if (!_s->connected() || millis() - t0 > 5000) {
        _eof = true;
        return -1;
      }
      vTaskDelay(pdMS_TO_TICKS(1));
    }
    int b = _s->read();
    if (b >= 0) _chunkRem--;
    return b;
  }

  size_t readBytes(char* buffer, size_t length) override {
    size_t count = 0;
    while (count < length && !_eof) {
      if (!_chunked) {
        size_t got = _s->readBytes(buffer + count, length - count);
        count += got;
        if (got == 0) break;
      } else {
        if (_chunkRem == 0 && !readNextChunkSize()) break;
        size_t got = _s->readBytes(buffer + count, min(length - count, _chunkRem));
        count += got;
        _chunkRem -= got;
        if (got == 0) break;
      }
    }
    return count;
  }

  int peek() override {
    if (_eof) return -1;
    if (!_chunked) return _s->peek();
    if (_chunkRem == 0 && !readNextChunkSize()) return -1;
    return _s->peek();
  }

  size_t write(uint8_t) override { return 0; }
};

// ================= HELPER FUNCTIONS ========================
String formatINR(float value) {
  long n = (long)round(value);
  if (n <= 0) return "0";
  String s = String(n);
  int len = s.length();
  if (len <= 3) return s;

  String last3 = s.substring(len - 3);
  String rest  = s.substring(0, len - 3);
  String formatted = "," + last3;

  for (int i = rest.length(); i > 0; i -= 2) {
    int start = max(0, i - 2);
    formatted = rest.substring(start, i) + formatted;
    if (start > 0) formatted = "," + formatted;
  }
  return formatted;
}

String formatStandardCommas(long n) {
  if (n <= 0) return "0";
  String s = String(n);
  String out = "";
  int cnt = 0;
  for (int i = s.length() - 1; i >= 0; i--) {
    out = s.charAt(i) + out;
    cnt++;
    if (cnt == 3 && i > 0) {
      out = "," + out;
      cnt = 0;
    }
  }
  return out;
}

String formatMarketCap(float capBillions) {
  if (capBillions <= 0.0f) return "--";
  if (capBillions >= 1000.0f) return "$" + String(capBillions / 1000.0f, 2) + "T";
  return "$" + String((int)round(capBillions)) + "B";
}

String formatMinutesToHHMM(float totalMin) {
  int m = ((int)round(totalMin) % 1440 + 1440) % 1440;
  char buf[8];
  snprintf(buf, sizeof(buf), "%02d:%02d", m / 60, m % 60);
  return String(buf);
}

String sanitizeAsciiText(const String& raw) {
  String clean = "";
  clean.reserve(raw.length());
  int len = raw.length();

  for (int i = 0; i < len; i++) {
    uint8_t c = (uint8_t)raw.charAt(i);
    if (c >= 32 && c <= 126) {
      clean += (char)c;
    } else if (c == '\n' || c == '\r' || c == '\t') {
      clean += ' ';
    } else if (c == 0xE2 && i + 2 < len) {
      uint8_t c1 = (uint8_t)raw.charAt(i + 1);
      uint8_t c2 = (uint8_t)raw.charAt(i + 2);
      if (c1 == 0x80 && (c2 == 0x93 || c2 == 0x94)) clean += '-';
      else if (c1 == 0x80 && (c2 == 0x98 || c2 == 0x99)) clean += '\'';
      else if (c1 == 0x80 && (c2 == 0x9C || c2 == 0x9D)) clean += '"';
      i += 2;
    } else if ((c & 0xE0) == 0xC0 && i + 1 < len) {
      i += 1;
    } else if ((c & 0xF0) == 0xE0 && i + 2 < len) {
      i += 2;
    } else if ((c & 0xF8) == 0xF0 && i + 3 < len) {
      i += 3;
    }
  }
  clean.trim();
  return clean;
}

String cleanXmlText(String s) {
  s.trim();
  if (s.startsWith("<![CDATA[")) s = s.substring(9);
  if (s.endsWith("]]>")) s = s.substring(0, s.length() - 3);
  s.replace("&amp;", "&");
  s.replace("&quot;", "\"");
  s.replace("&apos;", "'");
  s.replace("&#39;", "'");
  s.replace("&#039;", "'");
  s.replace("&#8216;", "'");
  s.replace("&#8217;", "'");
  s.replace("&#8220;", "\"");
  s.replace("&#8221;", "\"");
  s.replace("&#8211;", "-");
  s.replace("&#8212;", "-");
  s.replace("&nbsp;", " ");
  s.replace("&lt;", "<");
  s.replace("&gt;", ">");
  return sanitizeAsciiText(s);
}

String formatRssDateShort(const String& pubDate) {
  int comma = pubDate.indexOf(',');
  if (comma >= 0) {
    String rest = pubDate.substring(comma + 1);
    rest.trim();
    int sp1 = rest.indexOf(' ');
    if (sp1 > 0) {
      int sp2 = rest.indexOf(' ', sp1 + 1);
      if (sp2 > sp1) {
        String dayMon = rest.substring(0, sp2);
        dayMon.toUpperCase();
        return dayMon;
      }
    }
  }
  return "TODAY";
}

void splitTitleTwoLines(const String& rawTitle, int maxChars, String &line1, String &line2) {
  String clean = sanitizeAsciiText(rawTitle);
  if ((int)clean.length() <= maxChars) {
    line1 = clean;
    line2 = "";
    return;
  }

  int splitIdx = clean.lastIndexOf(' ', maxChars);
  if (splitIdx <= maxChars / 3) splitIdx = maxChars;

  line1 = clean.substring(0, splitIdx);
  line1.trim();

  String rem = clean.substring(splitIdx);
  rem.trim();
  if ((int)rem.length() > maxChars) {
    int cut2 = rem.lastIndexOf(' ', maxChars - 3);
    if (cut2 <= maxChars / 3) cut2 = maxChars - 3;
    line2 = rem.substring(0, cut2) + "...";
  } else {
    line2 = rem;
  }
}

void updateLiveTip(float arr[], int &count, float val) {
  if (val <= 0.0f || count <= 0) return;
  arr[count - 1] = val;
}

void recalculateCryptoInr() {
  if (usdToInr <= 50.0f) return;
  if (btcUsd > 1000.0f) {
    btcInr = btcUsd * usdToInr;
    updateLiveTip(btcMonthChart, btcMonthCount, btcInr);
  }
  if (ethUsd > 100.0f) ethInr = ethUsd * usdToInr;
  if (brentUsd > 10.0f) brentInr = brentUsd * usdToInr;
}

// ================= TOUCHSCREEN HANDLER (XPT2046) ===========
bool readScreenTap(uint16_t &xOut, uint16_t &yOut) {
#ifdef TOUCH_CS
  return tft.getTouch(&xOut, &yOut, 300);
#else
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
  digitalWrite(TFT_CS_PIN, HIGH);
  digitalWrite(TOUCH_CS_PIN, LOW);

  SPI.transfer(0xB1);
  uint16_t z1 = ((SPI.transfer(0x00) << 8) | SPI.transfer(0x00)) >> 3;
  SPI.transfer(0xC1);
  uint16_t z2 = ((SPI.transfer(0x00) << 8) | SPI.transfer(0x00)) >> 3;

  int pressure = (int)z1 + 4095 - (int)z2;
  if (pressure < 450 || z1 < 80) {
    digitalWrite(TOUCH_CS_PIN, HIGH);
    SPI.endTransaction();
    return false;
  }

  SPI.transfer(0x91);
  uint16_t rawY = ((SPI.transfer(0x00) << 8) | SPI.transfer(0x00)) >> 3;
  SPI.transfer(0xD1);
  uint16_t rawX = ((SPI.transfer(0x00) << 8) | SPI.transfer(0x00)) >> 3;
  SPI.transfer(0x80);
  SPI.transfer(0x00);
  SPI.transfer(0x00);

  digitalWrite(TOUCH_CS_PIN, HIGH);
  SPI.endTransaction();

  if (rawX < 150 || rawX > 3950 || rawY < 150 || rawY > 3950) return false;
  xOut = map(constrain(rawX, 250, 3850), 250, 3850, 0, 319);
  yOut = map(constrain(rawY, 250, 3850), 250, 3850, 0, 239);
  return true;
#endif
}

// ================= CUSTOM VECTOR GRAPHICS ==================
int drawRupeeSymbol(int x, int y, int h, uint16_t color) {
  int w = (h * 6) / 10;
  int bar2Y = y + (h * 32) / 100;
  int midY  = y + (h * 56) / 100;

  tft.drawFastHLine(x, y, w, color);
  tft.drawFastHLine(x, y + 1, w, color);
  tft.drawFastHLine(x, bar2Y, w, color);
  tft.drawFastHLine(x, bar2Y + 1, w, color);

  int curveX = x + (w * 58) / 100;
  tft.drawFastVLine(curveX, y, midY - y, color);
  tft.drawFastVLine(curveX + 1, y, midY - y, color);
  tft.drawFastHLine(x + 1, midY, curveX - x, color);
  tft.drawFastHLine(x + 1, midY + 1, curveX - x, color);

  tft.drawLine(x + 1, midY + 1, x + w - 1, y + h, color);
  tft.drawLine(x + 2, midY + 1, x + w, y + h, color);
  return w + 4;
}

void drawWifiBars(int x, int y, int rssi) {
  int bars = (rssi > -55) ? 4 : (rssi > -68) ? 3 : (rssi > -80) ? 2 : 1;
  for (int i = 0; i < 4; i++) {
    int barH = 4 + (i * 3);
    tft.fillRect(x + (i * 5), y + (13 - barH), 3, barH, (i < bars) ? ACCENT_GREEN : CARD_BORDER);
  }
}

void drawWeatherIcon(int cx, int cy, const String& cond) {
  tft.fillRect(cx - 14, cy - 14, 28, 28, CARD_BG);
  String c = cond;
  c.toLowerCase();

  if (c.indexOf("rain") >= 0 || c.indexOf("drizzle") >= 0 || c.indexOf("storm") >= 0) {
    tft.fillCircle(cx - 5, cy - 2, 5, TEXT_MUTED);
    tft.fillCircle(cx + 3, cy - 4, 7, TEXT_MUTED);
    tft.fillCircle(cx + 9, cy - 1, 5, TEXT_MUTED);
    tft.fillRect(cx - 5, cy - 2, 14, 5, TEXT_MUTED);
    tft.drawLine(cx - 4, cy + 6, cx - 6, cy + 11, ACCENT_CYAN);
    tft.drawLine(cx + 2, cy + 6, cx, cy + 11, ACCENT_CYAN);
    tft.drawLine(cx + 8, cy + 6, cx + 6, cy + 11, ACCENT_CYAN);
  } else if (c.indexOf("cloud") >= 0 || c.indexOf("overcast") >= 0) {
    tft.fillCircle(cx - 5, cy - 5, 5, ACCENT_GOLD);
    tft.fillCircle(cx - 3, cy + 1, 5, TFT_WHITE);
    tft.fillCircle(cx + 4, cy - 1, 7, TFT_WHITE);
    tft.fillCircle(cx + 10, cy + 2, 5, TFT_WHITE);
    tft.fillRect(cx - 3, cy + 1, 14, 5, TFT_WHITE);
  } else if (c.indexOf("haze") >= 0 || c.indexOf("mist") >= 0 || c.indexOf("fog") >= 0 || c.indexOf("smoke") >= 0) {
    tft.fillCircle(cx, cy - 3, 6, ACCENT_GOLD);
    tft.fillRoundRect(cx - 11, cy + 1, 22, 3, 1, TEXT_MUTED);
    tft.fillRoundRect(cx - 8, cy + 6, 18, 3, 1, ACCENT_CYAN);
  } else {
    tft.fillCircle(cx, cy, 7, ACCENT_GOLD);
    tft.drawCircle(cx, cy, 9, 0xA340);
    for (int a = 0; a < 360; a += 45) {
      float rad = a * 0.0174533f;
      tft.drawLine(cx + cos(rad) * 10, cy + sin(rad) * 10, cx + cos(rad) * 13, cy + sin(rad) * 13, ACCENT_GOLD);
    }
  }
}

void drawDollarIcon(int cx, int cy) {
  tft.fillCircle(cx, cy, 11, 0x0322);
  tft.drawCircle(cx, cy, 11, ACCENT_GREEN);
  tft.setTextColor(ACCENT_GREEN, 0x0322);
  tft.drawCentreString("$", cx, cy - 7, 2);
}

void drawBitcoinIcon(int cx, int cy) {
  tft.fillCircle(cx, cy, 11, 0x4180);
  tft.drawCircle(cx, cy, 11, ACCENT_ORANGE);
  tft.setTextColor(ACCENT_ORANGE, 0x4180);
  tft.drawCentreString("B", cx, cy - 7, 2);
}

void drawEthIcon(int cx, int cy) {
  tft.fillTriangle(cx, cy - 11, cx - 7, cy, cx, cy + 2, ACCENT_ETH);
  tft.fillTriangle(cx, cy - 11, cx + 7, cy, cx, cy + 2, 0xB5DF);
  tft.fillTriangle(cx, cy + 11, cx - 7, cy + 2, cx, cy + 4, ACCENT_ETH);
  tft.fillTriangle(cx, cy + 11, cx + 7, cy + 2, cx, cy + 4, 0xB5DF);
}

void drawBullionIcon(int x, int y, uint16_t mainCol, uint16_t lightCol, uint16_t darkCol) {
  tft.fillTriangle(x + 4, y, x + 18, y, x + 1, y + 8, lightCol);
  tft.fillTriangle(x + 18, y, x + 22, y + 8, x + 1, y + 8, mainCol);
  tft.fillRect(x + 1, y + 8, 22, 3, darkCol);
  tft.drawLine(x + 5, y + 2, x + 16, y + 2, TFT_WHITE);
}

void drawFuelPumpIcon(int x, int y, uint16_t color) {
  tft.fillRoundRect(x, y + 2, 11, 16, 2, color);
  tft.fillRect(x + 2, y + 4, 7, 5, BG_DARK);
  tft.fillRect(x - 1, y + 17, 13, 2, color);
  tft.drawFastVLine(x + 13, y + 5, 10, color);
  tft.drawFastHLine(x + 11, y + 15, 3, color);
  tft.drawLine(x + 13, y + 5, x + 15, y + 2, color);
}

void drawCylinderIcon(int x, int y, uint16_t color) {
  tft.drawFastHLine(x + 3, y, 8, color);
  tft.drawFastVLine(x + 3, y, 4, color);
  tft.drawFastVLine(x + 10, y, 4, color);
  tft.fillRect(x + 5, y + 2, 4, 3, color);
  tft.fillRoundRect(x + 1, y + 4, 12, 13, 4, color);
  tft.drawFastHLine(x + 2, y + 10, 10, BG_DARK);
  tft.drawRoundRect(x + 2, y + 16, 10, 3, 1, color);
}

void showLoadingScreen(const String& statusText, int percent, bool resetBox = false) {
  static bool initialized = false;
  if (resetBox) initialized = false;
  if (!initialized) {
    tft.fillScreen(BG_DARK);
    tft.drawRoundRect(25, 82, 270, 76, 8, CARD_BORDER);
    tft.fillRoundRect(26, 83, 268, 74, 7, CARD_BG);
    initialized = true;
  }

  tft.fillRect(34, 95, 252, 24, CARD_BG);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawCentreString(statusText, 160, 98, 2);

  tft.drawRoundRect(48, 128, 224, 14, 4, CARD_BORDER);
  tft.fillRect(50, 130, 220, 10, BG_DARK);
  int fillW = (220 * constrain(percent, 0, 100)) / 100;
  if (fillW > 0) tft.fillRoundRect(50, 130, fillW, 10, 3, ACCENT_CYAN);
}

void drawRedBlinkingButton() {
  if (currentPage == 2) return;
  if (redDotState) {
    tft.fillCircle(10, 13, 4, LIVE_RED_ON);
    tft.drawCircle(10, 13, 5, LIVE_RED_ON);
  } else {
    tft.drawCircle(10, 13, 5, HEADER_BG);
    tft.fillCircle(10, 13, 4, LIVE_RED_OFF);
  }
}

void drawHeaderBar(const String& title) {
  tft.fillRect(0, 0, 320, 27, HEADER_BG);
  tft.drawFastHLine(0, 27, 320, CARD_BORDER);
  drawRedBlinkingButton();
  tft.setTextColor(TFT_WHITE, HEADER_BG);
  tft.drawString(title, 19, 6, 2);

  tft.drawFastVLine(192, 4, 19, CARD_BORDER);
  tft.setTextColor(ACCENT_CYAN, HEADER_BG);
  tft.drawString("CHANDIGARH", 197, 6, 2);
}

void drawPageDotsFooter() {
  tft.fillRect(0, 226, 320, 14, BG_DARK);
  int startX = 118; // Centered for 8 pages
  for (int i = 0; i < TOTAL_PAGES; i++) {
    int cx = startX + (i * 12);
    if (i == currentPage) {
      tft.fillRoundRect(cx - 4, 230, 8, 5, 2, ACCENT_CYAN);
    } else {
      tft.fillCircle(cx, 232, 2, CARD_BORDER);
    }
  }
}

void updateHeaderClock1Sec() {
  if (currentPage == 2) return;

  struct tm timeinfo;
  char timeStr[10] = "--:--:--";
  char dateStr[10] = "-- ---";

  if (getLocalTime(&timeinfo, 5)) {
    strftime(timeStr, sizeof(timeStr), "%H:%M:%S", &timeinfo);
    strftime(dateStr, sizeof(dateStr), "%d %b", &timeinfo);
  }

  tft.setTextPadding(54);
  tft.setTextColor(TFT_WHITE, HEADER_BG);
  tft.drawRightString(timeStr, 188, 4, 1);
  tft.setTextColor(TEXT_MUTED, HEADER_BG);
  tft.drawRightString(dateStr, 188, 14, 1);
  tft.setTextPadding(0);

  drawWifiBars(297, 7, WiFi.RSSI());
}

void drawCardBase(int x, int y, int w, int h, uint16_t accentColor) {
  tft.fillRoundRect(x, y, w, h, 6, CARD_BG);
  tft.drawRoundRect(x, y, w, h, 6, CARD_BORDER);
  tft.fillRoundRect(x + 1, y + 5, 4, h - 10, 2, accentColor);
}

// ================= PAGE 1: MAIN DASHBOARD ==================
void updateWeatherValuesOnly() {
  if (currentPage != 0) return;

  taskENTER_CRITICAL(&dataMux);
  float t = tempC;
  int h   = humidity;
  String desc = weatherDesc;
  taskEXIT_CRITICAL(&dataMux);

  tft.fillRect(15, 45, 102, 23, CARD_BG);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  int tempW = tft.drawString(String(t, 1), 16, 46, 4);
  tft.drawCircle(16 + tempW + 4, 49, 3, ACCENT_CYAN);
  tft.setTextColor(ACCENT_CYAN, CARD_BG);
  tft.drawString("C", 16 + tempW + 10, 46, 2);

  tft.setTextPadding(98);
  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawString(desc + " " + String(h) + "%", 16, 70, 1);
  tft.setTextPadding(0);
  drawWeatherIcon(132, 55, desc);
}

void updateAllMarketValuesPage0() {
  if (currentPage != 0) return;

  taskENTER_CRITICAL(&dataMux);
  float fx   = usdToInr;
  float nif  = niftyPrice;
  float nifP = niftyChangePct;
  float sen  = sensexPrice;
  float senP = sensexChangePct;
  float btc  = btcInr;
  float eth  = ethInr;
  float gld  = goldInr10g;
  float slv  = silverInr1kg;
  taskEXIT_CRITICAL(&dataMux);

  int rOff = drawRupeeSymbol(174, 48, 17, ACCENT_GREEN);
  tft.setTextPadding(92 - rOff);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString(fx > 0 ? String(fx, 2) : "--", 174 + rOff, 46, 4);

  bool up1 = (nifP >= 0.0f);
  tft.setTextPadding(54);
  tft.setTextColor(up1 ? ACCENT_GREEN : ACCENT_RED, CARD_BG);
  tft.drawRightString((up1 ? "+" : "") + String(nifP, 2) + "%", 154, 90, 1);
  tft.setTextPadding(138);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString(nif > 0 ? formatINR(nif) : "--", 16, 103, 4);

  bool up2 = (senP >= 0.0f);
  tft.setTextPadding(54);
  tft.setTextColor(up2 ? ACCENT_GREEN : ACCENT_RED, CARD_BG);
  tft.drawRightString((up2 ? "+" : "") + String(senP, 2) + "%", 306, 90, 1);
  tft.setTextPadding(140);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString(sen > 0 ? formatINR(sen) : "--", 168, 103, 4);

  int btcOff = drawRupeeSymbol(43, 157, 13, ACCENT_ORANGE);
  tft.setTextPadding(112 - btcOff);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString(btc > 0 ? formatINR(btc) : "--", 43 + btcOff, 155, 2);

  int ethOff = drawRupeeSymbol(191, 157, 13, ACCENT_ETH);
  tft.setTextPadding(118 - ethOff);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString(eth > 0 ? formatINR(eth) : "--", 191 + ethOff, 155, 2);

  int goldOff = drawRupeeSymbol(16, 205, 13, ACCENT_GOLD);
  tft.setTextPadding(136 - goldOff);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString(gld > 0 ? formatINR(gld) : "--", 16 + goldOff, 203, 2);

  int silOff = drawRupeeSymbol(174, 205, 13, ACCENT_SILVER);
  tft.setTextPadding(136 - silOff);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString(slv > 0 ? formatINR(slv) : "--", 174 + silOff, 203, 2);

  tft.setTextPadding(0);
}

void drawPage0Dashboard() {
  tft.fillScreen(BG_DARK);
  drawHeaderBar("MARKET PULSE");
  updateHeaderClock1Sec();

  drawCardBase(6, 31, 150, 49, ACCENT_CYAN);
  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawString("WEATHER", 16, 35, 1);
  updateWeatherValuesOnly();

  drawCardBase(164, 31, 150, 49, ACCENT_GREEN);
  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawString("1 USD TO INR", 174, 35, 1);
  tft.setTextColor(ACCENT_GREEN, CARD_BG);
  tft.drawString("LIVE SPOT FX", 174, 70, 1);
  drawDollarIcon(293, 55);

  drawCardBase(6, 84, 308, 47, ACCENT_BLUE);
  tft.drawFastVLine(160, 90, 35, CARD_BORDER);
  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawString("NIFTY 50", 16, 90, 1);
  tft.drawString("SENSEX", 168, 90, 1);

  drawCardBase(6, 135, 308, 44, ACCENT_ORANGE);
  tft.drawFastVLine(160, 141, 32, CARD_BORDER);
  drawBitcoinIcon(25, 157);
  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawString("BITCOIN (INR)", 43, 141, 1);
  drawEthIcon(176, 157);
  tft.drawString("ETHEREUM (INR)", 191, 141, 1);

  drawCardBase(6, 183, 150, 41, ACCENT_GOLD);
  tft.setTextColor(ACCENT_GOLD, CARD_BG);
  tft.drawString("24K GOLD (10g)", 16, 188, 1);
  drawBullionIcon(124, 187, ACCENT_GOLD, 0xFFF2, 0xB420);

  drawCardBase(164, 183, 150, 41, ACCENT_SILVER);
  tft.setTextColor(ACCENT_SILVER, CARD_BG);
  tft.drawString("SILVER (1kg)", 174, 188, 1);
  drawBullionIcon(282, 187, ACCENT_SILVER, TFT_WHITE, 0x7BEF);

  updateAllMarketValuesPage0();
  drawPageDotsFooter();
}

// ================= PAGE 2: PAST 1-MONTH CHARTS =============
void drawMonthSparklineWidget(int x, int y, int w, int h, const String& title,
                              float data[], int count, float liveVal,
                              uint16_t lineCol, uint16_t fillCol, bool isRupee) {
  drawCardBase(x, y, w, h, lineCol);

  tft.setTextColor(lineCol, CARD_BG);
  int titleW = tft.drawString(title, x + 10, y + 6, 1);

  if (count >= 2 && data[0] > 0.0f) {
    float pct30d = ((data[count - 1] - data[0]) / data[0]) * 100.0f;
    tft.setTextColor(pct30d >= 0.0f ? ACCENT_GREEN : ACCENT_RED, CARD_BG);
    tft.drawString((pct30d >= 0.0f ? " +" : " ") + String(pct30d, 1) + "%", x + 10 + titleW, y + 6, 1);
  }

  String liveStr = (isRupee ? "Rs " : "") + formatINR(liveVal);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawRightString(liveStr, x + w - 8, y + 5, 2);

  int plotX = x + 10;
  int plotY = y + 23;
  int plotW = w - 18;
  int plotH = h - 38;
  tft.drawFastHLine(plotX, plotY + plotH / 2, plotW, 0x18E4);

  if (count < 2) {
    tft.setTextColor(TEXT_MUTED, CARD_BG);
    tft.drawCentreString("Loading 1-month data...", plotX + plotW / 2, plotY + plotH / 2 - 4, 1);
    return;
  }

  float minV = data[0], maxV = data[0];
  for (int i = 1; i < count; i++) {
    if (data[i] < minV) minV = data[i];
    if (data[i] > maxV) maxV = data[i];
  }
  float span = max(0.01f, maxV - minV);

  for (int i = 0; i < count - 1; i++) {
    int x1 = plotX + (i * plotW) / (count - 1);
    int x2 = plotX + ((i + 1) * plotW) / (count - 1);
    int y1 = plotY + plotH - (int)(((data[i] - minV) / span) * plotH);
    int y2 = plotY + plotH - (int)(((data[i + 1] - minV) / span) * plotH);

    for (int sx = x1; sx <= x2; sx++) {
      int sy = (x2 == x1) ? y1 : y1 + ((y2 - y1) * (sx - x1)) / (x2 - x1);
      if (sy < plotY + plotH) tft.drawFastVLine(sx, sy, (plotY + plotH) - sy, fillCol);
    }
    tft.drawLine(x1, y1, x2, y2, lineCol);
    tft.drawLine(x1, y1 + 1, x2, y2 + 1, lineCol);
  }

  int tipY = plotY + plotH - (int)(((data[count - 1] - minV) / span) * plotH);
  tft.fillCircle(plotX + plotW, tipY, 3, TFT_WHITE);
  tft.drawCircle(plotX + plotW, tipY, 4, lineCol);

  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawString("1M L:" + formatINR(minV), plotX, y + h - 11, 1);
  tft.drawRightString("H:" + formatINR(maxV), x + w - 8, y + h - 11, 1);
}

void updateMonthChartsOnly() {
  if (currentPage != 1) return;

  float bCopy[CHART_LEN], gCopy[CHART_LEN], nCopy[CHART_LEN];
  int bCnt, gCnt, nCnt;
  float bVal, gVal, nVal;

  taskENTER_CRITICAL(&dataMux);
  bCnt = btcMonthCount; gCnt = goldMonthCount; nCnt = niftyMonthCount;
  bVal = btcInr; gVal = goldInr10g; nVal = niftyPrice;
  memcpy(bCopy, btcMonthChart, sizeof(bCopy));
  memcpy(gCopy, goldMonthChart, sizeof(gCopy));
  memcpy(nCopy, niftyMonthChart, sizeof(nCopy));
  taskEXIT_CRITICAL(&dataMux);

  drawMonthSparklineWidget(6, 31, 308, 93, "BITCOIN - PAST 1 MONTH (INR)", bCopy, bCnt, bVal, ACCENT_ORANGE, 0x28C0, true);
  drawMonthSparklineWidget(6, 128, 150, 96, "24K GOLD (1M)", gCopy, gCnt, gVal, ACCENT_GOLD, 0x2940, true);
  drawMonthSparklineWidget(164, 128, 150, 96, "NIFTY 50 (1M)", nCopy, nCnt, nVal, ACCENT_BLUE, 0x0946, false);
}

void drawPage1MonthCharts() {
  tft.fillScreen(BG_DARK);
  drawHeaderBar("1-MONTH CHARTS");
  updateHeaderClock1Sec();
  updateMonthChartsOnly();
  drawPageDotsFooter();
}

// ================= PAGE 3: FULL-SCREEN ANALOG CLOCK ONLY =====
void drawThickHand(int cx, int cy, float angleRad, int length, int tailLen, int halfWidth, uint16_t color, uint16_t innerCol) {
  float s = sin(angleRad), c = -cos(angleRad);
  float px = -c, py = s;

  int tipX  = cx + (int)round(s * length), tipY  = cy + (int)round(c * length);
  int baseX = cx - (int)round(s * tailLen), baseY = cy - (int)round(c * tailLen);

  tft.fillTriangle(baseX + (int)round(px * halfWidth), baseY + (int)round(py * halfWidth),
                   baseX - (int)round(px * halfWidth), baseY - (int)round(py * halfWidth),
                   tipX, tipY, color);
  if (innerCol != color && halfWidth >= 2) {
    tft.drawLine(cx, cy, cx + (int)round(s * (length * 0.72f)), cy + (int)round(c * (length * 0.72f)), innerCol);
  }
}

void drawAnalogDialMarkings() {
  tft.drawCircle(CLK_CX, CLK_CY, CLK_R - 14, 0x18E4);
  tft.setTextColor(ACCENT_GOLD, BG_DARK);
  tft.drawCentreString("12", CLK_CX, CLK_CY - CLK_R + 17, 2);
  tft.drawCentreString("6",  CLK_CX, CLK_CY + CLK_R - 31, 2);
  tft.drawCentreString("9",  CLK_CX - CLK_R + 22, CLK_CY - 7, 2);
  tft.drawCentreString("3",  CLK_CX + CLK_R - 22, CLK_CY - 7, 2);
}

void updateAnalogClockHands1Sec() {
  if (currentPage != 2) return;

  struct tm timeinfo;
  int sec = 0, min = 0, hr = 10;
  if (getLocalTime(&timeinfo, 5)) {
    sec = timeinfo.tm_sec;
    min = timeinfo.tm_min;
    hr  = timeinfo.tm_hour % 12;
  }

  float secAngle  = sec * 0.104719755f;
  float minAngle  = (min + sec / 60.0f) * 0.104719755f;
  float hourAngle = (hr + min / 60.0f) * 0.523598775f;

  if (prevSecAngle > -900.0f) {
    drawThickHand(CLK_CX, CLK_CY, prevHourAngle, 52, 10, 4, BG_DARK, BG_DARK);
    drawThickHand(CLK_CX, CLK_CY, prevMinAngle,  78, 12, 3, BG_DARK, BG_DARK);
    tft.drawLine(CLK_CX - (int)round(sin(prevSecAngle) * 20), CLK_CY + (int)round(cos(prevSecAngle) * 20),
                 CLK_CX + (int)round(sin(prevSecAngle) * 88), CLK_CY - (int)round(cos(prevSecAngle) * 88), BG_DARK);
  }

  drawAnalogDialMarkings();
  drawThickHand(CLK_CX, CLK_CY, hourAngle, 52, 10, 4, TFT_WHITE, ACCENT_CYAN);
  drawThickHand(CLK_CX, CLK_CY, minAngle,  78, 12, 3, ACCENT_CYAN, TFT_WHITE);

  int sx = CLK_CX + (int)round(sin(secAngle) * 88), sy = CLK_CY - (int)round(cos(secAngle) * 88);
  int tx = CLK_CX - (int)round(sin(secAngle) * 20), ty = CLK_CY + (int)round(cos(secAngle) * 20);
  tft.drawLine(tx, ty, sx, sy, LIVE_RED_ON);
  tft.fillCircle(tx, ty, 2, LIVE_RED_ON);

  tft.fillCircle(CLK_CX, CLK_CY, 6, ACCENT_GOLD);
  tft.drawCircle(CLK_CX, CLK_CY, 6, TFT_WHITE);
  tft.fillCircle(CLK_CX, CLK_CY, 3, LIVE_RED_ON);

  prevSecAngle = secAngle; prevMinAngle = minAngle; prevHourAngle = hourAngle;
}

void drawPage2AnalogClockOnly() {
  tft.fillScreen(BG_DARK);
  prevSecAngle = prevMinAngle = prevHourAngle = -999.0f;

  tft.drawCircle(CLK_CX, CLK_CY, CLK_R + 2, CARD_BORDER);
  tft.drawCircle(CLK_CX, CLK_CY, CLK_R + 1, ACCENT_CYAN);
  tft.drawCircle(CLK_CX, CLK_CY, CLK_R,     CARD_BORDER);

  for (int i = 0; i < 60; i++) {
    float a = i * 0.104719755f;
    float s = sin(a), c = -cos(a);
    bool isHour = (i % 5 == 0), isCardinal = (i % 15 == 0);
    int rOuter = CLK_R - 3;
    int rInner = isCardinal ? (CLK_R - 13) : (isHour ? (CLK_R - 10) : (CLK_R - 6));
    uint16_t tickCol = isCardinal ? ACCENT_GOLD : (isHour ? TFT_WHITE : TEXT_MUTED);

    int x1 = CLK_CX + (int)round(s * rInner), y1 = CLK_CY + (int)round(c * rInner);
    int x2 = CLK_CX + (int)round(s * rOuter), y2 = CLK_CY + (int)round(c * rOuter);
    tft.drawLine(x1, y1, x2, y2, tickCol);
    if (isHour) {
      tft.drawLine(x1 + 1, y1, x2 + 1, y2, tickCol);
      tft.drawLine(x1, y1 + 1, x2, y2 + 1, tickCol);
    }
  }
  updateAnalogClockHands1Sec();
}

// ================= PAGE 4: LIVE 5s SHARE PRICE + MARKET CAP =
void updateBigCompaniesValuesOnly() {
  if (currentPage != 3) return;

  CompanyQuote localComp[7];
  taskENTER_CRITICAL(&dataMux);
  for (int i = 0; i < 7; i++) localComp[i] = bigCompanies[i];
  taskEXIT_CRITICAL(&dataMux);

  for (int i = 0; i < 7; i++) {
    int y = 30 + i * 28;
    if (!localComp[i].valid || localComp[i].sharePrice <= 0.0f) {
      tft.setTextPadding(140);
      tft.setTextColor(TEXT_MUTED, CARD_BG);
      tft.drawRightString("Syncing...", 306, y + 9, 1);
      continue;
    }

    bool isUp = (localComp[i].changePct >= 0.0f);
    tft.setTextPadding(46);
    tft.setTextColor(isUp ? ACCENT_GREEN : ACCENT_RED, CARD_BG);
    tft.drawRightString((isUp ? "+" : "") + String(localComp[i].changePct, 1) + "%", 156, y + 9, 1);

    String priceStr = localComp[i].isKrwStock
                        ? formatStandardCommas((long)round(localComp[i].sharePrice))
                        : ("$" + String(localComp[i].sharePrice, 2));
    tft.setTextPadding(80);
    tft.setTextColor(TFT_WHITE, CARD_BG);
    tft.drawRightString(priceStr, 240, y + 5, 2);

    tft.setTextPadding(56);
    tft.setTextColor(ACCENT_CYAN, BG_DARK);
    tft.drawRightString(formatMarketCap(localComp[i].marketCapBillions), 306, y + 5, 2);
  }
  tft.setTextPadding(0);
}

void drawPage3BigCompanies() {
  tft.fillScreen(BG_DARK);
  drawHeaderBar("BIG TECH");
  updateHeaderClock1Sec();

  for (int i = 0; i < 7; i++) {
    int y = 30 + i * 28;
    drawCardBase(6, y, 308, 26, bigCompanies[i].accentCol);
    tft.setTextColor(TFT_WHITE, CARD_BG);
    tft.drawString(bigCompanies[i].name, 15, y + 5, 2);
    tft.fillRoundRect(246, y + 3, 64, 20, 4, BG_DARK);
    tft.drawRoundRect(246, y + 3, 64, 20, 4, CARD_BORDER);
  }
  updateBigCompaniesValuesOnly();
  drawPageDotsFooter();
}

// ================= PAGE 5: 4-DAY WEATHER FORECAST ==========
void drawPage4Forecast() {
  tft.fillScreen(BG_DARK);
  drawHeaderBar("4-DAY FORECAST");
  updateHeaderClock1Sec();

  ForecastDay localDays[4];
  taskENTER_CRITICAL(&dataMux);
  for (int i = 0; i < 4; i++) localDays[i] = forecastDays[i];
  taskEXIT_CRITICAL(&dataMux);

  for (int i = 0; i < 4; i++) {
    int x = 7 + i * 78;
    int y = 32, h = 191, cardW = 72;

    tft.fillRoundRect(x, y, cardW, h, 7, CARD_BG);
    tft.drawRoundRect(x, y, cardW, h, 7, (i == 0) ? ACCENT_CYAN : CARD_BORDER);
    tft.fillRoundRect(x + 12, y + 1, cardW - 24, 3, 1, (i == 0) ? ACCENT_CYAN : ACCENT_BLUE);

    if (!localDays[i].valid) {
      tft.setTextColor(TEXT_MUTED, CARD_BG);
      tft.drawCentreString("--", x + cardW / 2, y + 85, 2);
      continue;
    }

    tft.setTextColor(TFT_WHITE, CARD_BG);
    tft.drawCentreString(localDays[i].dayName, x + cardW / 2, y + 10, 2);
    tft.setTextColor(TEXT_MUTED, CARD_BG);
    tft.drawCentreString(localDays[i].dateStr, x + cardW / 2, y + 29, 1);

    drawWeatherIcon(x + cardW / 2, y + 63, localDays[i].cond);
    tft.setTextColor(ACCENT_CYAN, CARD_BG);
    tft.drawCentreString(localDays[i].cond, x + cardW / 2, y + 91, 1);
    tft.drawFastHLine(x + 10, y + 107, cardW - 20, CARD_BORDER);

    tft.setTextColor(ACCENT_GOLD, CARD_BG);
    tft.drawCentreString(String((int)round(localDays[i].maxTemp)) + " C", x + cardW / 2, y + 116, 4);
    tft.setTextColor(TEXT_MUTED, CARD_BG);
    tft.drawCentreString("Low " + String((int)round(localDays[i].minTemp)) + " C", x + cardW / 2, y + 148, 1);

    tft.fillRoundRect(x + 10, y + 165, cardW - 20, 16, 4, BG_DARK);
    tft.setTextColor(ACCENT_CYAN, BG_DARK);
    tft.drawCentreString("HUM " + String(localDays[i].humidity) + "%", x + cardW / 2, y + 169, 1);
  }
  drawPageDotsFooter();
}

// ================= PAGE 6: ASTRONOMY (MOON & GOLDEN HOUR) ==
float computeSolarEventMinutes(int dayOfYear, float zenithDeg, bool isSunrise) {
  float gamma = (2.0f * PI / 365.0f) * (dayOfYear - 1.0f);
  float eqtime = 229.18f * (0.000075f + 0.001868f * cos(gamma) - 0.032077f * sin(gamma)
                 - 0.014615f * cos(2.0f * gamma) - 0.040849f * sin(2.0f * gamma));
  float decl = 0.006918f - 0.399912f * cos(gamma) + 0.070257f * sin(gamma)
               - 0.006758f * cos(2.0f * gamma) + 0.000907f * sin(2.0f * gamma)
               - 0.002697f * cos(3.0f * gamma) + 0.00148f * sin(3.0f * gamma);

  float latRad = CHANDIGARH_LAT * DEG_TO_RAD;
  float cosHA = constrain((cos(zenithDeg * DEG_TO_RAD) / (cos(latRad) * cos(decl))) - tan(latRad) * tan(decl), -1.0f, 1.0f);
  float haDeg = acos(cosHA) * RAD_TO_DEG;
  return 720.0f - 4.0f * (CHANDIGARH_LON + (isSunrise ? 1.0f : -1.0f) * haDeg) - eqtime + 330.0f;
}

float computeLiveSolarElevation(int dayOfYear, float nowMinutesIST) {
  float gamma = (2.0f * PI / 365.0f) * (dayOfYear - 1.0f + ((nowMinutesIST / 60.0f) - 12.0f) / 24.0f);
  float eqtime = 229.18f * (0.000075f + 0.001868f * cos(gamma) - 0.032077f * sin(gamma)
                 - 0.014615f * cos(2.0f * gamma) - 0.040849f * sin(2.0f * gamma));
  float decl = 0.006918f - 0.399912f * cos(gamma) + 0.070257f * sin(gamma)
               - 0.006758f * cos(2.0f * gamma) + 0.000907f * sin(2.0f * gamma)
               - 0.002697f * cos(3.0f * gamma) + 0.00148f * sin(3.0f * gamma);

  float trueSolarMin = fmod(nowMinutesIST + eqtime + 4.0f * CHANDIGARH_LON - 330.0f + 1440.0f, 1440.0f);
  float haDeg = (trueSolarMin / 4.0f < 0.0f) ? (trueSolarMin / 4.0f + 180.0f) : (trueSolarMin / 4.0f - 180.0f);
  float latRad = CHANDIGARH_LAT * DEG_TO_RAD;
  float sinElev = sin(latRad) * sin(decl) + cos(latRad) * cos(decl) * cos(haDeg * DEG_TO_RAD);
  return asin(constrain(sinElev, -1.0f, 1.0f)) * RAD_TO_DEG;
}

void drawShadedMoon3D(int cx, int cy, int r, double phase) {
  tft.drawCircle(cx, cy, r + 2, 0x18E4);
  double termFactor = cos(2.0 * PI * phase);
  bool waxing = (phase <= 0.5);

  for (int dy = -r; dy <= r; dy++) {
    int halfChord = (int)round(sqrt((double)(r * r - dy * dy)));
    if (halfChord <= 0) continue;
    tft.drawFastHLine(cx - halfChord, cy + dy, halfChord * 2 + 1, MOON_DARK);

    int termX = (int)round((double)halfChord * termFactor);
    int litStart = waxing ? (cx + termX) : (cx - halfChord);
    int litEnd   = waxing ? (cx + halfChord) : (cx - termX);

    if (litEnd >= litStart) {
      tft.drawFastHLine(litStart, cy + dy, litEnd - litStart + 1, MOON_LIT);
      int c1 = (dy + 9) * (dy + 9);
      if (c1 < 64) {
        int cw = (int)sqrt(64.0 - c1);
        int cs = max(litStart, cx - 10 - cw), ce = min(litEnd, cx - 10 + cw);
        if (ce >= cs) tft.drawFastHLine(cs, cy + dy, ce - cs + 1, MOON_CRATER);
      }
      int c2 = (dy - 11) * (dy - 11);
      if (c2 < 36) {
        int cw = (int)sqrt(36.0 - c2);
        int cs = max(litStart, cx + 8 - cw), ce = min(litEnd, cx + 8 + cw);
        if (ce >= cs) tft.drawFastHLine(cs, cy + dy, ce - cs + 1, MOON_CRATER);
      }
    }
  }
  tft.drawCircle(cx, cy, r, CARD_BORDER);
}

String getMoonPhaseName(double phase) {
  if (phase < 0.03 || phase >= 0.97) return "NEW MOON";
  if (phase < 0.22) return "WAX CRESCENT";
  if (phase < 0.28) return "FIRST QTR";
  if (phase < 0.47) return "WAX GIBBOUS";
  if (phase < 0.53) return "FULL MOON";
  if (phase < 0.72) return "WAN GIBBOUS";
  if (phase < 0.78) return "LAST QTR";
  return "WAN CRESCENT";
}

void redrawAstroVisualsMinute(struct tm &timeinfo, time_t nowUtc) {
  const double SYNODIC_SEC = 2551442.861;
  const long REF_NEW_MOON  = 947182440L;
  double ageSec = fmod((double)(nowUtc - REF_NEW_MOON), SYNODIC_SEC);
  if (ageSec < 0.0) ageSec += SYNODIC_SEC;

  double phase    = ageSec / SYNODIC_SEC;
  double illumPct = 50.0 * (1.0 - cos(2.0 * PI * phase));
  double ageDays  = ageSec / 86400.0;

  double targetPhase = (phase < 0.5) ? 0.5 : 1.0;
  const char* nextTag = (phase < 0.5) ? "FULL IN " : "NEW IN ";
  double hrsToNext = ((targetPhase - phase) * SYNODIC_SEC) / 3600.0;

  tft.fillRect(14, 44, 128, 174, CARD_BG);
  drawShadedMoon3D(77, 86, 35, phase);

  tft.setTextColor(ACCENT_GOLD, CARD_BG);
  tft.drawCentreString(getMoonPhaseName(phase), 77, 130, 2);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawCentreString(String(illumPct, 1) + "% ILLUM", 77, 151, 2);
  tft.drawFastHLine(20, 173, 114, CARD_BORDER);
  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawCentreString("AGE: " + String(ageDays, 1) + " DAYS", 77, 181, 1);
  tft.setTextColor(ACCENT_CYAN, CARD_BG);
  tft.drawCentreString(String(nextTag) + String((int)(hrsToNext / 24.0)) + "d " + String((int)fmod(hrsToNext, 24.0)) + "h", 77, 198, 1);

  int doy = timeinfo.tm_yday + 1;
  float sunriseMin = computeSolarEventMinutes(doy, 90.833f, true);
  float sunsetMin  = computeSolarEventMinutes(doy, 90.833f, false);
  float nowMin     = timeinfo.tm_hour * 60.0f + timeinfo.tm_min + timeinfo.tm_sec / 60.0f;

  tft.fillRect(162, 46, 146, 84, CARD_BG);
  int arcCx = 235, arcCy = 104, arcRx = 56, arcRy = 44;
  tft.drawFastHLine(168, arcCy, 134, CARD_BORDER);

  for (int deg = 0; deg <= 180; deg += 5) {
    float rad = deg * DEG_TO_RAD;
    tft.drawPixel(arcCx - (int)round(cos(rad) * arcRx), arcCy - (int)round(sin(rad) * arcRy),
                  (deg > 20 && deg < 160) ? ACCENT_GOLD : ACCENT_ORANGE);
  }

  if (nowMin >= sunriseMin && nowMin <= sunsetMin) {
    float sunRad = ((nowMin - sunriseMin) / max(1.0f, sunsetMin - sunriseMin)) * PI;
    int sunX = arcCx - (int)round(cos(sunRad) * arcRx);
    int sunY = arcCy - (int)round(sin(sunRad) * arcRy);
    tft.fillCircle(sunX, sunY, 6, ACCENT_GOLD);
    tft.drawCircle(sunX, sunY, 8, ACCENT_ORANGE);
  } else {
    tft.setTextColor(TEXT_MUTED, CARD_BG);
    tft.drawCentreString("BELOW HORIZON", arcCx, arcCy - 24, 1);
  }

  tft.setTextColor(ACCENT_GOLD, CARD_BG);
  tft.drawString("RISE " + formatMinutesToHHMM(sunriseMin), 165, 113, 1);
  tft.drawRightString("SET " + formatMinutesToHHMM(sunsetMin), 306, 113, 1);
}

void updateAstronomyLive1Sec() {
  if (currentPage != 5) return;

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 5)) return;
  time_t nowUtc = time(nullptr);

  if (timeinfo.tm_min != lastAstroMinute) {
    lastAstroMinute = timeinfo.tm_min;
    redrawAstroVisualsMinute(timeinfo, nowUtc);
  }

  int doy = timeinfo.tm_yday + 1;
  float sunriseMin    = computeSolarEventMinutes(doy, 90.833f, true);
  float sunsetMin     = computeSolarEventMinutes(doy, 90.833f, false);
  float goldenMornEnd = computeSolarEventMinutes(doy, 84.0f, true);
  float goldenEveBeg  = computeSolarEventMinutes(doy, 84.0f, false);
  float blueEveEnd    = computeSolarEventMinutes(doy, 96.0f, false);

  float nowSec  = timeinfo.tm_hour * 3600.0f + timeinfo.tm_min * 60.0f + timeinfo.tm_sec;
  float nowMin  = nowSec / 60.0f;
  float elevDeg = computeLiveSolarElevation(doy, nowMin);

  const char* skyState = "NIGHT SKY";
  uint16_t stateCol    = ACCENT_CYAN;
  const char* nextLbl  = "SUNRISE IN";
  float targetSec      = (sunriseMin + 1440.0f) * 60.0f;

  if (nowMin < sunriseMin) {
    skyState = (elevDeg > -6.0f) ? "BLUE HOUR" : "NIGHT SKY";
    nextLbl = "SUNRISE IN"; targetSec = sunriseMin * 60.0f;
  } else if (nowMin < goldenMornEnd) {
    skyState = "GOLDEN HOUR"; stateCol = ACCENT_GOLD;
    nextLbl = "DAYLIGHT IN"; targetSec = goldenMornEnd * 60.0f;
  } else if (nowMin < goldenEveBeg) {
    skyState = "DAYLIGHT"; stateCol = ACCENT_GREEN;
    nextLbl = "GOLDEN HR IN"; targetSec = goldenEveBeg * 60.0f;
  } else if (nowMin < sunsetMin) {
    skyState = "GOLDEN HOUR"; stateCol = ACCENT_GOLD;
    nextLbl = "SUNSET IN"; targetSec = sunsetMin * 60.0f;
  } else if (nowMin < blueEveEnd) {
    skyState = "BLUE HOUR"; stateCol = ACCENT_ETH;
    nextLbl = "NIGHT IN"; targetSec = blueEveEnd * 60.0f;
  }

  long remSec = max(0L, (long)round(targetSec - nowSec));
  char cdBuf[12];
  snprintf(cdBuf, sizeof(cdBuf), "%02ld:%02ld:%02ld", remSec / 3600L, (remSec % 3600L) / 60L, remSec % 60L);

  tft.setTextPadding(84);
  tft.setTextColor(stateCol, CARD_BG);
  tft.drawString(skyState, 164, 152, 1);
  tft.setTextPadding(54);
  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawRightString("ALT " + String(elevDeg, 1) + "d", 306, 152, 1);
  tft.setTextPadding(140);
  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawString(nextLbl, 164, 171, 1);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString(cdBuf, 164, 186, 4);
  tft.setTextPadding(0);
}

void drawPage5Astronomy() {
  tft.fillScreen(BG_DARK);
  drawHeaderBar("ASTRONOMY");
  updateHeaderClock1Sec();

  drawCardBase(6, 31, 142, 192, ACCENT_GOLD);
  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawString("LUNAR PHASE", 16, 35, 1);

  drawCardBase(154, 31, 160, 104, ACCENT_ORANGE);
  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawString("SOLAR ARC", 164, 35, 1);

  drawCardBase(154, 139, 160, 84, ACCENT_CYAN);
  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawString("SKY & GOLDEN HOUR", 164, 142, 1);

  lastAstroMinute = -1;
  updateAstronomyLive1Sec();
  drawPageDotsFooter();
}

// ================= PAGE 7: LIVE CHANDIGARH FUEL + BRENT ====
void updateFuelPageLiveValuesOnly() {
  if (currentPage != 6) return;

  taskENTER_CRITICAL(&dataMux);
  float pInr = petrolInr, dInr = dieselInr, cInr = cngInr, lInr = lpgInr;
  bool synced = fuelLiveSynced;
  float bUsd = brentUsd, bPct = brentChangePct, bInr = brentInr;
  taskEXIT_CRITICAL(&dataMux);

  const char* statusTag = synced ? "LIVE CHANDIGARH" : "CHANDIGARH OMC";
  uint16_t statusCol    = synced ? ACCENT_CYAN : TEXT_MUTED;

  int pOff = drawRupeeSymbol(16, 52, 17, ACCENT_ORANGE);
  tft.setTextPadding(110 - pOff);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString(String(pInr, 2), 16 + pOff, 50, 4);
  tft.setTextPadding(110);
  tft.setTextColor(statusCol, CARD_BG);
  tft.drawString(statusTag, 16, 84, 1);

  int dOff = drawRupeeSymbol(174, 52, 17, ACCENT_BLUE);
  tft.setTextPadding(110 - dOff);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString(String(dInr, 2), 174 + dOff, 50, 4);
  tft.setTextPadding(110);
  tft.setTextColor(statusCol, CARD_BG);
  tft.drawString(statusTag, 174, 84, 1);

  int cOff = drawRupeeSymbol(16, 125, 17, ACCENT_GREEN);
  tft.setTextPadding(110 - cOff);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString(String(cInr, 2), 16 + cOff, 123, 4);
  tft.setTextPadding(110);
  tft.setTextColor(statusCol, CARD_BG);
  tft.drawString(statusTag, 16, 157, 1);

  int lOff = drawRupeeSymbol(174, 125, 17, ACCENT_RED);
  tft.setTextPadding(110 - lOff);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString(String(lInr, 2), 174 + lOff, 123, 4);
  tft.setTextPadding(110);
  tft.setTextColor(statusCol, CARD_BG);
  tft.drawString(statusTag, 174, 157, 1);

  bool bUp = (bPct >= 0.0f);
  tft.setTextPadding(48);
  tft.setTextColor(bUp ? ACCENT_GREEN : ACCENT_RED, CARD_BG);
  tft.drawRightString((bUp ? "+" : "") + String(bPct, 2) + "%", 184, 183, 1);

  tft.setTextPadding(165);
  tft.setTextColor(TFT_WHITE, CARD_BG);
  tft.drawString((bUsd > 10.0f) ? ("$" + String(bUsd, 2) + " / bbl") : "--", 16, 198, 2);

  int bInrOff = drawRupeeSymbol(198, 200, 13, ACCENT_GOLD);
  tft.setTextPadding(108 - bInrOff);
  tft.setTextColor(ACCENT_GOLD, CARD_BG);
  tft.drawString((bInr > 500.0f) ? formatINR(bInr) : "--", 198 + bInrOff, 198, 2);
  tft.setTextPadding(0);
}

void drawPage6IndiaFuel() {
  tft.fillScreen(BG_DARK);
  drawHeaderBar("CHD FUEL");
  updateHeaderClock1Sec();

  drawCardBase(6, 31, 150, 68, ACCENT_ORANGE);
  tft.setTextColor(ACCENT_ORANGE, CARD_BG);
  tft.drawString("PETROL (1 LITRE)", 16, 36, 1);
  drawFuelPumpIcon(132, 47, ACCENT_ORANGE);

  drawCardBase(164, 31, 150, 68, ACCENT_BLUE);
  tft.setTextColor(ACCENT_BLUE, CARD_BG);
  tft.drawString("DIESEL (1 LITRE)", 174, 36, 1);
  drawFuelPumpIcon(290, 47, ACCENT_BLUE);

  drawCardBase(6, 104, 150, 68, ACCENT_GREEN);
  tft.setTextColor(ACCENT_GREEN, CARD_BG);
  tft.drawString("CNG (1 KG)", 16, 109, 1);
  drawFuelPumpIcon(132, 120, ACCENT_GREEN);

  drawCardBase(164, 104, 150, 68, ACCENT_RED);
  tft.setTextColor(ACCENT_RED, CARD_BG);
  tft.drawString("LPG (14.2 KG CYL)", 174, 109, 1);
  drawCylinderIcon(292, 120, ACCENT_RED);

  drawCardBase(6, 177, 308, 46, ACCENT_GOLD);
  tft.drawFastVLine(190, 183, 34, CARD_BORDER);
  tft.setTextColor(TEXT_MUTED, CARD_BG);
  tft.drawString("BRENT CRUDE (LIVE)", 16, 183, 1);
  tft.drawString("INR / BARREL", 198, 183, 1);

  updateFuelPageLiveValuesOnly();
  drawPageDotsFooter();
}

// ================= PAGE 8: DAILY TECH UPDATES ==============
void updateTechUpdatesValuesOnly() {
  if (currentPage != 7) return;

  TechUpdateItem localNews[4];
  String statusCopy;
  taskENTER_CRITICAL(&dataMux);
  for (int i = 0; i < 4; i++) localNews[i] = techUpdates[i];
  statusCopy = techStatusMsg;
  taskEXIT_CRITICAL(&dataMux);

  uint16_t badgeCols[4] = {ACCENT_CYAN, ACCENT_ORANGE, ACCENT_GREEN, ACCENT_GOLD};

  for (int i = 0; i < 4; i++) {
    int y = 30 + i * 48;
    tft.fillRect(31, y + 4, 277, 38, CARD_BG);

    if (!localNews[i].valid || localNews[i].headline.length() == 0) {
      tft.setTextColor(TEXT_MUTED, CARD_BG);
      tft.drawString((i == 0) ? statusCopy : "Waiting for tech headlines...", 34, y + 18, 1);
      continue;
    }

    String l1 = "", l2 = "";
    splitTitleTwoLines(localNews[i].headline, 45, l1, l2);

    tft.setTextColor(TFT_WHITE, CARD_BG);
    tft.drawString(l1, 33, y + 5, 1);
    if (l2.length() > 0) tft.drawString(l2, 33, y + 16, 1);

    tft.setTextColor(badgeCols[i], CARD_BG);
    tft.drawString(localNews[i].publisher, 33, y + 31, 1);
    tft.setTextColor(TEXT_MUTED, CARD_BG);
    tft.drawRightString(localNews[i].dateLabel, 306, y + 31, 1);
  }
}

void drawPage7TechUpdates() {
  tft.fillScreen(BG_DARK);
  drawHeaderBar("TECH UPDATES");
  updateHeaderClock1Sec();

  uint16_t badgeCols[4] = {ACCENT_CYAN, ACCENT_ORANGE, ACCENT_GREEN, ACCENT_GOLD};
  for (int i = 0; i < 4; i++) {
    int y = 30 + i * 48;
    drawCardBase(6, y, 308, 46, badgeCols[i]);
    tft.fillRoundRect(11, y + 6, 18, 34, 3, BG_DARK);
    tft.drawRoundRect(11, y + 6, 18, 34, 3, CARD_BORDER);
    tft.setTextColor(badgeCols[i], BG_DARK);
    tft.drawCentreString("#" + String(i + 1), 20, y + 19, 1);
  }

  updateTechUpdatesValuesOnly();
  drawPageDotsFooter();
}

// ================= TOUCH PAGE MANAGER ======================
void switchToPage(int newPage) {
  currentPage = newPage;
  if (currentPage == 0) drawPage0Dashboard();
  else if (currentPage == 1) drawPage1MonthCharts();
  else if (currentPage == 2) drawPage2AnalogClockOnly();
  else if (currentPage == 3) drawPage3BigCompanies();
  else if (currentPage == 4) drawPage4Forecast();
  else if (currentPage == 5) drawPage5Astronomy();
  else if (currentPage == 6) drawPage6IndiaFuel();
  else if (currentPage == 7) drawPage7TechUpdates();
}

// ================= HTTPS FETCHERS (RUN ON CORE 0) ==========
String fetchOneShotHTTPS(const String& url, int &httpCodeOut, bool useBrowserAgent = false, const char* referer = nullptr) {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  String payload = "";
  httpCodeOut = -1;

  http.setTimeout(3500);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setUserAgent(useBrowserAgent
    ? "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36"
    : "ESP32-SmartDisplay/7.1 (https://github.com/Kartikbadrhan45)");
  if (referer != nullptr) http.addHeader("Referer", referer);

  if (http.begin(client, url)) {
    httpCodeOut = http.GET();
    if (httpCodeOut == HTTP_CODE_OK) payload = http.getString();
    http.end();
  }
  vTaskDelay(pdMS_TO_TICKS(10));
  return payload;
}

bool streamParseTechRssFeed(const char* url, const char* fallbackPub, String &errReason) {
  WiFiClientSecure client;
  client.setInsecure();
  client.setHandshakeTimeout(10);

  HTTPClient http;
  http.setTimeout(6000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setUserAgent("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
  http.addHeader("Accept-Encoding", "identity");

  const char* hdrKeys[] = {"Transfer-Encoding"};
  http.collectHeaders(hdrKeys, 1);

  if (!http.begin(client, url)) {
    errReason = "RSS connect failed";
    return false;
  }

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    errReason = "RSS HTTP " + String(code) + " (retrying...)";
    http.end();
    vTaskDelay(pdMS_TO_TICKS(10));
    return false;
  }

  bool isChunked = http.header("Transfer-Encoding").equalsIgnoreCase("chunked") || (http.getSize() < 0);
  HttpBodyStream bodyStream(http.getStreamPtr(), isChunked);

  TechUpdateItem parsed[4];
  for (int i = 0; i < 4; i++) parsed[i].valid = false;

  int slot = 0;
  bool inItem = false, inTag = false;
  String curTag = "", tagName = "", tagBody = "";
  String itemTitle = "", itemSource = "", itemDate = "";

  unsigned long startMs = millis();
  while (slot < 4 && (millis() - startMs < 7500)) {
    int b = bodyStream.read();
    if (b < 0) {
      if (!http.connected() && !bodyStream.available()) break;
      vTaskDelay(pdMS_TO_TICKS(1));
      continue;
    }

    char c = (char)b;
    if (c == '<') {
      if (inItem && curTag.length() > 0 && tagBody.length() > 0) {
        if (curTag == "title" && itemTitle.length() == 0) itemTitle = cleanXmlText(tagBody);
        else if (curTag == "source" && itemSource.length() == 0) itemSource = cleanXmlText(tagBody);
        else if (curTag == "pubdate" && itemDate.length() == 0) itemDate = cleanXmlText(tagBody);
      }
      inTag = true;
      tagName = "";
      tagBody = "";
      continue;
    }

    if (inTag) {
      if (c == '>') {
        inTag = false;
        int sp = tagName.indexOf(' ');
        if (sp > 0) tagName = tagName.substring(0, sp);
        tagName.toLowerCase();

        if (tagName == "item") {
          inItem = true; itemTitle = ""; itemSource = ""; itemDate = ""; curTag = "";
        } else if (tagName == "/item" && inItem) {
          if (itemTitle.length() > 4) {
            int dashPos = itemTitle.lastIndexOf(" - ");
            if (dashPos > 10 && dashPos < (int)itemTitle.length() - 3) {
              if (itemSource.length() == 0) itemSource = itemTitle.substring(dashPos + 3);
              itemTitle = itemTitle.substring(0, dashPos);
            }
            itemTitle.trim();
            itemSource.trim();
            if (itemSource.length() == 0) itemSource = String(fallbackPub);
            if (itemSource.length() > 26) itemSource = itemSource.substring(0, 26);

            parsed[slot].headline  = itemTitle;
            parsed[slot].publisher = itemSource;
            parsed[slot].dateLabel = formatRssDateShort(itemDate);
            parsed[slot].valid     = true;
            slot++;
          }
          inItem = false; curTag = "";
        } else if (inItem) {
          curTag = tagName.startsWith("/") ? "" : tagName;
        }
      } else if (tagName.length() < 20) {
        tagName += c;
      }
      continue;
    }

    if (inItem && (curTag == "title" || curTag == "source" || curTag == "pubdate") && tagBody.length() < 240) {
      tagBody += c;
    }
  }

  http.end();
  vTaskDelay(pdMS_TO_TICKS(10));

  if (slot > 0) {
    taskENTER_CRITICAL(&dataMux);
    for (int i = 0; i < 4; i++) {
      if (parsed[i].valid) techUpdates[i] = parsed[i];
    }
    taskEXIT_CRITICAL(&dataMux);
    return true;
  }

  errReason = "No headlines parsed (retrying...)";
  return false;
}

void fetchDailyTechUpdates() {
  String errReason = "Syncing daily tech updates...";
  if (streamParseTechRssFeed(TECH_NEWS_PRIMARY_URL, "Google Tech", errReason)) return;
  if (streamParseTechRssFeed(TECH_NEWS_BACKUP_URL, "TechCrunch", errReason)) return;

  taskENTER_CRITICAL(&dataMux);
  techStatusMsg = errReason;
  taskEXIT_CRITICAL(&dataMux);
}

float extractNumberAfterKeyword(const String& lowerText, const char* keyword, float minVal, float maxVal, int scanWindow = 55) {
  int pos = lowerText.indexOf(keyword);
  while (pos >= 0) {
    int start = pos + strlen(keyword);
    int end   = min((int)lowerText.length(), start + scanWindow);
    String numStr = "";
    bool foundDigit = false, foundDot = false;

    for (int i = start; i < end; i++) {
      char ch = lowerText.charAt(i);
      if (ch >= '0' && ch <= '9') {
        foundDigit = true;
        numStr += ch;
      } else if (ch == '.' && foundDigit && !foundDot) {
        foundDot = true;
        numStr += ch;
      } else if (foundDigit) {
        break;
      }
    }

    if (numStr.length() > 0) {
      float val = numStr.toFloat();
      if (val >= minVal && val <= maxVal) return val;
    }
    pos = lowerText.indexOf(keyword, start);
  }
  return 0.0f;
}

void streamParseFuelWebpage(const char* url, float &pOut, float &dOut, float &cOut, float &lOut) {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(3500);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setUserAgent("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");

  if (!http.begin(client, url)) return;
  if (http.GET() != HTTP_CODE_OK) {
    http.end();
    return;
  }

  WiFiClient *stream = http.getStreamPtr();
  String textWin = "";
  textWin.reserve(260);
  bool inTag = false, inEntity = false, inScriptOrStyle = false;
  String tagName = "";
  tagName.reserve(16);

  unsigned long startMs = millis();
  while (http.connected() && (millis() - startMs < 4500)) {
    while (stream->available()) {
      char c = (char)stream->read();
      if (c == '<') { inTag = true; tagName = ""; continue; }
      if (inTag) {
        if (c == '>') {
          inTag = false;
          tagName.toLowerCase();
          if (tagName.startsWith("script") || tagName.startsWith("style")) inScriptOrStyle = true;
          else if (tagName.startsWith("/script") || tagName.startsWith("/style")) inScriptOrStyle = false;
          if (textWin.length() > 0 && textWin.charAt(textWin.length() - 1) != ' ') textWin += ' ';
        } else if (tagName.length() < 12 && c != ' ' && c != '\t' && c != '\r' && c != '\n') {
          tagName += c;
        }
        continue;
      }
      if (inScriptOrStyle) continue;
      if (c == '&') { inEntity = true; continue; }
      if (inEntity) {
        if (c == ';' || c == ' ') { inEntity = false; textWin += ' '; }
        continue;
      }
      if ((unsigned char)c < 32) c = ' ';
      if (c >= 'A' && c <= 'Z') c += 32;
      if (c == ' ' && textWin.length() > 0 && textWin.charAt(textWin.length() - 1) == ' ') continue;
      textWin += c;

      if (textWin.length() >= 220) {
        if (pOut <= 0.0f) pOut = extractNumberAfterKeyword(textWin, "petrol", 70.0f, 150.0f, 45);
        if (dOut <= 0.0f) dOut = extractNumberAfterKeyword(textWin, "diesel", 60.0f, 140.0f, 45);
        if (cOut <= 0.0f) cOut = extractNumberAfterKeyword(textWin, "cng",    50.0f, 140.0f, 45);
        if (lOut <= 0.0f) lOut = extractNumberAfterKeyword(textWin, "14.2",  600.0f, 1400.0f, 70);
        textWin.remove(0, 110);
      }
    }
    if (pOut > 0.0f && dOut > 0.0f && cOut > 0.0f && lOut > 0.0f) break;
    vTaskDelay(pdMS_TO_TICKS(5));
  }

  if (textWin.length() > 0) {
    if (pOut <= 0.0f) pOut = extractNumberAfterKeyword(textWin, "petrol", 70.0f, 150.0f, 45);
    if (dOut <= 0.0f) dOut = extractNumberAfterKeyword(textWin, "diesel", 60.0f, 140.0f, 45);
    if (cOut <= 0.0f) cOut = extractNumberAfterKeyword(textWin, "cng",    50.0f, 140.0f, 45);
    if (lOut <= 0.0f) lOut = extractNumberAfterKeyword(textWin, "14.2",  600.0f, 1400.0f, 70);
  }
  http.end();
}

void fetchChandigarhFuelLive() {
  float p = 0.0f, d = 0.0f, c = 0.0f, l = 0.0f, dummy = 999.0f;
  streamParseFuelWebpage(CHD_FUEL_PRIMARY_URL, p, d, c, l);
  if (p <= 0.0f) streamParseFuelWebpage(CHD_PETROL_BACKUP_URL, p, dummy, dummy, dummy);
  if (d <= 0.0f) streamParseFuelWebpage(CHD_DIESEL_BACKUP_URL, dummy, d, dummy, dummy);
  if (l <= 0.0f) streamParseFuelWebpage(CHD_LPG_URL, dummy, dummy, dummy, l);

  taskENTER_CRITICAL(&dataMux);
  if (p > 70.0f)  { petrolInr = p; fuelLiveSynced = true; }
  if (d > 60.0f)  { dieselInr = d; fuelLiveSynced = true; }
  if (c > 50.0f)  { cngInr    = c; fuelLiveSynced = true; }
  if (l > 600.0f) { lpgInr    = l; fuelLiveSynced = true; }
  taskEXIT_CRITICAL(&dataMux);
}

void fetchCrypto() {
  int code = 0;
  String res = fetchOneShotHTTPS(CRYPTO_LIVE_URL, code, false);
  float b = 0.0f, e = 0.0f;

  if (code == HTTP_CODE_OK && res.length() > 0) {
    JsonDocument doc;
    if (!deserializeJson(doc, res)) {
      b = doc["BTC"]["USD"] | 0.0f;
      e = doc["ETH"]["USD"] | 0.0f;
    }
  }
  if (b <= 1000.0f) {
    String rB = fetchOneShotHTTPS(COINBASE_BTC_URL, code, false);
    JsonDocument doc;
    if (code == HTTP_CODE_OK && !deserializeJson(doc, rB)) b = atof(doc["data"]["amount"] | "0");
  }
  if (e <= 100.0f) {
    String rE = fetchOneShotHTTPS(COINBASE_ETH_URL, code, false);
    JsonDocument doc;
    if (code == HTTP_CODE_OK && !deserializeJson(doc, rE)) e = atof(doc["data"]["amount"] | "0");
  }

  taskENTER_CRITICAL(&dataMux);
  if (b > 1000.0f) btcUsd = b;
  if (e > 100.0f)  ethUsd = e;
  recalculateCryptoInr();
  taskEXIT_CRITICAL(&dataMux);
}

void fetchWeather() {
  int code = 0;
  String url = "https://api.openweathermap.org/data/2.5/weather?q=" + String(CITY) +
               "&units=metric&appid=" + String(WEATHER_API_KEY);
  String res = fetchOneShotHTTPS(url, code, false);
  if (code == HTTP_CODE_OK && res.length() > 0) {
    JsonDocument doc;
    if (!deserializeJson(doc, res)) {
      taskENTER_CRITICAL(&dataMux);
      tempC       = doc["main"]["temp"] | 0.0f;
      humidity    = doc["main"]["humidity"] | 0;
      weatherDesc = String(doc["weather"][0]["main"] | "Clear");
      taskEXIT_CRITICAL(&dataMux);
    }
  }
}

void fetchFourDayForecast() {
  int code = 0;
  String url = "https://api.openweathermap.org/data/2.5/forecast?q=" + String(CITY) +
               "&units=metric&cnt=32&appid=" + String(WEATHER_API_KEY);
  String res = fetchOneShotHTTPS(url, code, false);
  if (code != HTTP_CODE_OK || res.length() == 0) return;

  JsonDocument filter;
  filter["list"][0]["dt"] = true;
  filter["list"][0]["main"]["temp_min"] = true;
  filter["list"][0]["main"]["temp_max"] = true;
  filter["list"][0]["main"]["humidity"] = true;
  filter["list"][0]["weather"][0]["main"] = true;

  JsonDocument doc;
  if (deserializeJson(doc, res, DeserializationOption::Filter(filter))) return;

  ForecastDay parsed[4];
  for (int i = 0; i < 4; i++) {
    parsed[i].valid = false; parsed[i].minTemp = 999.0f; parsed[i].maxTemp = -999.0f;
  }

  long todayDayNum = (time(nullptr) + GMT_OFFSET_SEC) / 86400L;
  int daySlot = -1;
  long currentBucketDay = -1;
  const char* dayNames[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};

  for (JsonObject item : doc["list"].as<JsonArray>()) {
    long dt = item["dt"] | 0L;
    if (dt <= 0) continue;
    long localEpoch = dt + GMT_OFFSET_SEC;
    long dayNum = localEpoch / 86400L;
    if (dayNum <= todayDayNum) continue;

    if (dayNum != currentBucketDay) {
      if (++daySlot >= 4) break;
      currentBucketDay = dayNum;
      time_t tLocal = (time_t)localEpoch;
      struct tm *tmInfo = gmtime(&tLocal);
      parsed[daySlot].dayName = String(dayNames[tmInfo->tm_wday]);
      char dBuf[10];
      strftime(dBuf, sizeof(dBuf), "%d %b", tmInfo);
      parsed[daySlot].dateStr  = String(dBuf);
      parsed[daySlot].cond     = String(item["weather"][0]["main"] | "Clear");
      parsed[daySlot].humidity = item["main"]["humidity"] | 0;
      parsed[daySlot].valid    = true;
    }

    float tMin = item["main"]["temp_min"] | 0.0f;
    float tMax = item["main"]["temp_max"] | 0.0f;
    if (tMin < parsed[daySlot].minTemp) parsed[daySlot].minTemp = tMin;
    if (tMax > parsed[daySlot].maxTemp) parsed[daySlot].maxTemp = tMax;

    int localHour = (localEpoch % 86400L) / 3600L;
    if (localHour >= 11 && localHour <= 15) {
      parsed[daySlot].cond     = String(item["weather"][0]["main"] | "Clear");
      parsed[daySlot].humidity = item["main"]["humidity"] | 0;
    }
  }

  taskENTER_CRITICAL(&dataMux);
  for (int i = 0; i < 4; i++) forecastDays[i] = parsed[i];
  taskEXIT_CRITICAL(&dataMux);
}

void fetchYahooQuote(const String& symbol, float &priceOut, float &changePctOut) {
  static bool toggleHost = false;
  toggleHost = !toggleHost;
  String host = toggleHost ? "https://query1.finance.yahoo.com" : "https://query2.finance.yahoo.com";

  int code = 0;
  String res = fetchOneShotHTTPS(host + "/v8/finance/chart/" + symbol + "?interval=1m&range=1d", code, true);
  if (code != HTTP_CODE_OK || res.length() == 0) {
    String altHost = toggleHost ? "https://query2.finance.yahoo.com" : "https://query1.finance.yahoo.com";
    res = fetchOneShotHTTPS(altHost + "/v8/finance/chart/" + symbol + "?interval=1m&range=1d", code, true);
  }
  if (code != HTTP_CODE_OK || res.length() == 0) return;

  JsonDocument filter;
  filter["chart"]["result"][0]["meta"]["regularMarketPrice"] = true;
  filter["chart"]["result"][0]["meta"]["chartPreviousClose"] = true;

  JsonDocument doc;
  if (deserializeJson(doc, res, DeserializationOption::Filter(filter))) return;

  float price = doc["chart"]["result"][0]["meta"]["regularMarketPrice"] | 0.0f;
  float prev  = doc["chart"]["result"][0]["meta"]["chartPreviousClose"] | 0.0f;
  if (price > 0.0f) {
    priceOut = price;
    if (prev > 0.0f) changePctOut = ((price - prev) / prev) * 100.0f;
  }
}

void fetchUsdKrwRate() {
  float rate = 0.0f, dummyPct = 0.0f;
  fetchYahooQuote("USDKRW%3DX", rate, dummyPct);
  if (rate > 900.0f && rate < 2000.0f) {
    taskENTER_CRITICAL(&dataMux);
    usdToKrw = rate;
    taskEXIT_CRITICAL(&dataMux);
  }
}

void fetchBigCompaniesLive(bool fullSweep) {
  static int rrIndex = 0;
  int countToFetch = fullSweep ? 7 : 3;

  taskENTER_CRITICAL(&dataMux);
  float currentKrw = usdToKrw;
  taskEXIT_CRITICAL(&dataMux);

  for (int step = 0; step < countToFetch; step++) {
    int idx = fullSweep ? step : rrIndex;
    if (!fullSweep) rrIndex = (rrIndex + 1) % 7;

    float p = 0.0f, pct = 0.0f;
    fetchYahooQuote(bigCompanies[idx].yahooSym, p, pct);
    if (p > 0.0f) {
      float priceUsd = bigCompanies[idx].isKrwStock ? (p / currentKrw) : p;
      taskENTER_CRITICAL(&dataMux);
      bigCompanies[idx].sharePrice        = p;
      bigCompanies[idx].marketCapBillions = priceUsd * bigCompanies[idx].sharesOutBillions;
      bigCompanies[idx].changePct         = pct;
      bigCompanies[idx].valid             = true;
      taskEXIT_CRITICAL(&dataMux);
    }
  }
}

void fetchYahooOneMonthHistory(const String& symbol, float chartArr[], int &chartCount, float scaleFactor) {
  int code = 0;
  String res = fetchOneShotHTTPS("https://query1.finance.yahoo.com/v8/finance/chart/" + symbol + "?interval=1d&range=1mo", code, true);
  if (code != HTTP_CODE_OK || res.length() == 0) return;

  JsonDocument filter;
  filter["chart"]["result"][0]["indicators"]["quote"][0]["close"] = true;

  JsonDocument doc;
  if (deserializeJson(doc, res, DeserializationOption::Filter(filter))) return;

  JsonArray closes = doc["chart"]["result"][0]["indicators"]["quote"][0]["close"].as<JsonArray>();
  if (!closes.isNull() && closes.size() > 1) {
    float tempArr[CHART_LEN];
    int tempCount = 0;
    int total = closes.size();
    int step  = max(1, total / CHART_LEN);
    for (int i = 0; i < total && tempCount < CHART_LEN; i += step) {
      float c = closes[i] | 0.0f;
      if (c > 0.0f) tempArr[tempCount++] = c * scaleFactor;
    }
    if (tempCount > 1) {
      taskENTER_CRITICAL(&dataMux);
      chartCount = tempCount;
      memcpy(chartArr, tempArr, tempCount * sizeof(float));
      taskEXIT_CRITICAL(&dataMux);
    }
  }
}

void fetchAllDailyHistoryCharts() {
  taskENTER_CRITICAL(&dataMux);
  float fx = usdToInr;
  taskEXIT_CRITICAL(&dataMux);

  if (fx > 60.0f) {
    fetchYahooOneMonthHistory("BTC-USD", btcMonthChart, btcMonthCount, fx);
    float goldScale = (1.0f / 31.1034768f) * 10.0f * fx * GOLD_INDIA_MULTIPLIER;
    fetchYahooOneMonthHistory("GC%3DF", goldMonthChart, goldMonthCount, goldScale);
  }
  fetchYahooOneMonthHistory("%5ENSEI", niftyMonthChart, niftyMonthCount, 1.0f);
}

void fetchLiveUsdInrAndStocks() {
  float fxRate = 0.0f, fxPct = 0.0f;
  fetchYahooQuote("USDINR%3DX", fxRate, fxPct);

  if (fxRate <= 60.0f || fxRate >= 150.0f) {
    int code = 0;
    String res = fetchOneShotHTTPS("https://cdn.jsdelivr.net/npm/@fawazahmed0/currency-api@latest/v1/currencies/usd.min.json", code, false);
    if (code == HTTP_CODE_OK && res.length() > 0) {
      JsonDocument filter;
      filter["usd"]["inr"] = true;
      JsonDocument doc;
      if (!deserializeJson(doc, res, DeserializationOption::Filter(filter))) {
        fxRate = doc["usd"]["inr"] | 0.0f;
      }
    }
  }

  float nPrice = 0.0f, nPct = 0.0f, sPrice = 0.0f, sPct = 0.0f, bPrice = 0.0f, bPct = 0.0f;
  fetchYahooQuote("%5ENSEI", nPrice, nPct);
  fetchYahooQuote("%5EBSESN", sPrice, sPct);
  fetchYahooQuote("BZ%3DF",   bPrice, bPct);

  taskENTER_CRITICAL(&dataMux);
  if (fxRate > 60.0f && fxRate < 150.0f) usdToInr = fxRate;
  if (nPrice > 1000.0f) {
    niftyPrice = nPrice; niftyChangePct = nPct;
    updateLiveTip(niftyMonthChart, niftyMonthCount, niftyPrice);
  }
  if (sPrice > 1000.0f) { sensexPrice = sPrice; sensexChangePct = sPct; }
  if (bPrice > 10.0f)   { brentUsd = bPrice; brentChangePct = bPct; }
  recalculateCryptoInr();
  taskEXIT_CRITICAL(&dataMux);
}

float fetchGoldApiUsdOz(const String& symbol) {
  int code = 0;
  String res = fetchOneShotHTTPS("https://api.gold-api.com/price/" + symbol, code, false);
  if (code == HTTP_CODE_OK && res.length() > 0) {
    JsonDocument doc;
    if (!deserializeJson(doc, res)) return doc["price"] | 0.0f;
  }
  return 0.0f;
}

bool fetchGoldPriceOrgINR(float &xauInrOzOut, float &xagInrOzOut) {
  int code = 0;
  String res = fetchOneShotHTTPS("https://data-asg.goldprice.org/dbXRates/INR", code, true, "https://goldprice.org/");
  if (code == HTTP_CODE_OK && res.length() > 0) {
    JsonDocument filter;
    filter["items"][0]["xauPrice"] = true;
    filter["items"][0]["xagPrice"] = true;
    JsonDocument doc;
    if (!deserializeJson(doc, res, DeserializationOption::Filter(filter))) {
      float xau = doc["items"][0]["xauPrice"] | 0.0f;
      float xag = doc["items"][0]["xagPrice"] | 0.0f;
      if (xau > 50000.0f && xag > 1000.0f) {
        xauInrOzOut = xau; xagInrOzOut = xag;
        return true;
      }
    }
  }
  return false;
}

void fetchLiveGoldAndSilver() {
  taskENTER_CRITICAL(&dataMux);
  float currentFx = usdToInr;
  taskEXIT_CRITICAL(&dataMux);

  float xauInrOz = 0.0f, xagInrOz = 0.0f;
  if (currentFx > 60.0f) {
    float xauUsd = fetchGoldApiUsdOz("XAU");
    float xagUsd = fetchGoldApiUsdOz("XAG");
    if (xauUsd > 1000.0f) xauInrOz = xauUsd * currentFx;
    if (xagUsd > 10.0f)   xagInrOz = xagUsd * currentFx;
  }
  if (xauInrOz <= 50000.0f || xagInrOz <= 1000.0f) {
    float gpXau = 0.0f, gpXag = 0.0f;
    if (fetchGoldPriceOrgINR(gpXau, gpXag)) {
      if (xauInrOz <= 50000.0f) xauInrOz = gpXau;
      if (xagInrOz <= 1000.0f)  xagInrOz = gpXag;
    }
  }

  float rawGold10g   = (xauInrOz / 31.1034768f) * 10.0f;
  float rawSilver1kg = (xagInrOz / 31.1034768f) * 1000.0f;

  taskENTER_CRITICAL(&dataMux);
  if (rawGold10g > 15000.0f) {
    goldInr10g = rawGold10g * GOLD_INDIA_MULTIPLIER;
    updateLiveTip(goldMonthChart, goldMonthCount, goldInr10g);
  }
  if (rawSilver1kg > 30000.0f) silverInr1kg = rawSilver1kg * SILVER_INDIA_MULTIPLIER;
  taskEXIT_CRITICAL(&dataMux);
}

// ================= CORE 0 BACKGROUND NETWORK TASK ==========
void networkTask(void *pvParameters) {
  unsigned long lastMarketPoll  = millis();
  unsigned long lastDailyPoll   = millis();
  unsigned long lastWeatherPoll = millis();
  unsigned long lastTechRetry   = millis();

  for (;;) {
    unsigned long now = millis();

    if (now - lastMarketPoll >= MARKET_POLL_INTERVAL) {
      lastMarketPoll = now;
      fetchCrypto();
      fetchLiveUsdInrAndStocks();
      fetchLiveGoldAndSilver();
      fetchBigCompaniesLive(currentPage == 3);
      marketDataUpdated = true;
    }

    if (!techUpdates[0].valid && (now - lastTechRetry >= 15000UL)) {
      lastTechRetry = now;
      fetchDailyTechUpdates();
      techUpdatesUpdated = true;
    }

    if (now - lastDailyPoll >= DAILY_POLL_INTERVAL) {
      lastDailyPoll = now;
      fetchAllDailyHistoryCharts();
      dailyDataUpdated = true;
    }

    if (now - lastWeatherPoll >= WEATHER_INTERVAL) {
      lastWeatherPoll = now;
      fetchWeather();
      fetchFourDayForecast();
      fetchChandigarhFuelLive();
      fetchUsdKrwRate();
      weatherDataUpdated = true;

      fetchDailyTechUpdates();
      techUpdatesUpdated = true;
    }

    vTaskDelay(pdMS_TO_TICKS(40));
  }
}

void loadAllFeedsInitial() {
  showLoadingScreen("Syncing daily tech updates...", 14, true);
  fetchDailyTechUpdates();

  showLoadingScreen("Syncing Chandigarh weather & fuel...", 32, false);
  fetchWeather();
  fetchFourDayForecast();
  fetchChandigarhFuelLive();
  fetchUsdKrwRate();

  showLoadingScreen("Syncing live USD/INR, stocks & oil...", 52, false);
  fetchLiveUsdInrAndStocks();

  showLoadingScreen("Syncing live Gold & Silver...", 70, false);
  fetchCrypto();
  fetchLiveGoldAndSilver();

  showLoadingScreen("Syncing Big Tech & 1M charts...", 88, false);
  fetchBigCompaniesLive(true);
  fetchAllDailyHistoryCharts();

  showLoadingScreen("Ready! Tap screen to switch", 98, false);
}

// ================= SETUP & MAIN LOOP (CORE 1 DISPLAY) ======
void setup() {
  Serial.begin(115200);

  pinMode(TFT_CS_PIN, OUTPUT);
  digitalWrite(TFT_CS_PIN, HIGH);
  pinMode(TOUCH_CS_PIN, OUTPUT);
  digitalWrite(TOUCH_CS_PIN, HIGH);

  tft.init();
  tft.setRotation(1);

#ifdef TOUCH_CS
  uint16_t calData[5] = { 275, 3620, 264, 3532, 1 };
  tft.setTouch(calData);
#endif

  showLoadingScreen("Connecting to Wi-Fi...", 6, true);
  WiFi.mode(WIFI_STA);
  if (strlen(WIFI_PASSWORD) == 0) {
    WiFi.setMinSecurity(WIFI_AUTH_OPEN);
    WiFi.begin(WIFI_SSID);
  } else {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
  while (WiFi.status() != WL_CONNECTED) {
    delay(400);
    Serial.print(".");
  }

  configTime(GMT_OFFSET_SEC, 0, "pool.ntp.org", "time.nist.gov");
  struct tm tInfo;
  for (int i = 0; i < 15 && !getLocalTime(&tInfo, 200); i++) {
    delay(100);
  }

  loadAllFeedsInitial();
  switchToPage(0);

  unsigned long now = millis();
  lastBlinkTick = now;
  lastClockTick = now;

  xTaskCreatePinnedToCore(networkTask, "MarketNetTask", 12288, NULL, 1, NULL, 0);
}

void loop() {
  unsigned long now = millis();

  uint16_t tx = 0, ty = 0;
  if (now - lastTouchTime >= TOUCH_DEBOUNCE_MS && readScreenTap(tx, ty)) {
    lastTouchTime = now;
    if (tx < 85) {
      switchToPage((currentPage + TOTAL_PAGES - 1) % TOTAL_PAGES);
    } else {
      switchToPage((currentPage + 1) % TOTAL_PAGES);
    }
    return;
  }

  if (now - lastBlinkTick >= BLINK_INTERVAL_MS) {
    lastBlinkTick = now;
    redDotState = !redDotState;
    drawRedBlinkingButton();
  }

  if (now - lastClockTick >= CLOCK_INTERVAL_MS) {
    lastClockTick = now;
    if (currentPage == 2) {
      updateAnalogClockHands1Sec();
    } else {
      updateHeaderClock1Sec();
      if (currentPage == 5) updateAstronomyLive1Sec();
    }
  }

  if (marketDataUpdated) {
    marketDataUpdated = false;
    if (currentPage == 0) updateAllMarketValuesPage0();
    else if (currentPage == 1) updateMonthChartsOnly();
    else if (currentPage == 3) updateBigCompaniesValuesOnly();
    else if (currentPage == 6) updateFuelPageLiveValuesOnly();
  }

  if (techUpdatesUpdated) {
    techUpdatesUpdated = false;
    if (currentPage == 7) updateTechUpdatesValuesOnly();
  }

  if (dailyDataUpdated) {
    dailyDataUpdated = false;
    if (currentPage == 1) updateMonthChartsOnly();
  }

  if (weatherDataUpdated) {
    weatherDataUpdated = false;
    if (currentPage == 0) updateWeatherValuesOnly();
    else if (currentPage == 4) drawPage4Forecast();
    else if (currentPage == 6) updateFuelPageLiveValuesOnly();
  }

  delay(10);
}
