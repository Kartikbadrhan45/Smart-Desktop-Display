# ESP32 Smart Desktop Dashboard

![Platform](https://img.shields.io/badge/Platform-ESP32-blue?style=flat-square&logo=espressif)
![Display](https://img.shields.io/badge/Display-2.8%22%20ILI9341%20SPI%20TFT-00bcd4?style=flat-square)
![CAD](https://img.shields.io/badge/Enclosure-Autodesk%20Fusion%20360-orange?style=flat-square)
![License](https://img.shields.io/badge/License-MIT-green?style=flat-square)

A dual-core **ESP32** desktop telemetry and information hub paired with a **2.8-inch ILI9341 SPI TFT LCD touchscreen** and a custom **3D-printed enclosure** modeled in Autodesk Fusion 360. Tap anywhere on the screen to cycle forward (or tap the left edge to go back) across **8 real-time pages**.

> **Preview:** Add a photo of your assembled 3D-printed dashboard as `dashboard_preview.jpg` in the root folder.

---

## Dashboard Pages (8 Touch Screens)

| Page | Title | Live Telemetry & Features | Refresh Rate |
| :--- | :--- | :--- | :--- |
| **1** | **Market Pulse** | Local temperature/humidity, live `USD/INR` spot FX, `NIFTY 50` & `SENSEX`, `BTC` & `ETH` in INR, and Indian `24K Gold (10g)` & `Silver (1kg)` calibrated for import duty and GST | 5 seconds |
| **2** | **1-Month Charts** | Area-filled 30-day historical sparkline graphs with period high/low and percentage delta for `Bitcoin (INR)`, `24K Gold`, and `NIFTY 50` | Daily + live tip |
| **3** | **Analog Clock** | Full-screen, flicker-free sweep-second analog timepiece with cardinal tick markings | 1 second |
| **4** | **Big Tech** | Live share prices, daily percentage changes, and calculated market capitalizations for `NVIDIA`, `Apple`, `Microsoft`, `Google`, `Tesla`, `Samsung`, and `Amazon` | 5 seconds |
| **5** | **4-Day Forecast** | Multi-day weather cards with custom vector weather icons, min/max temperatures, and humidity badges | 30 minutes |
| **6** | **Astronomy** | Real-time 3D-shaded lunar phase & illumination tracker, solar elevation arc, sunrise/sunset times, and live **Golden Hour / Blue Hour** countdown | 1 second |
| **7** | **Local Fuel & Oil** | Live regional retail prices for `Petrol (1L)`, `Diesel (1L)`, `CNG (1Kg)`, and `LPG (14.2Kg)` alongside live `Brent Crude Oil` in USD and INR/bbl | 5 sec / 30 min |
| **8** | **Tech Updates** | Top 4 daily technology headlines streamed via keyless RSS with publisher and date tags | 30 minutes |

---

## System Architecture

* **Dual-Core FreeRTOS Split:**
  * **Core 0 (`networkTask`):** Handles all TLS/HTTPS handshakes, Yahoo Finance JSON filtering, OpenWeatherMap calls, HTML fuel-rate scraping, and chunked RSS XML streaming without stalling the display.
  * **Core 1 (`loop`):** Dedicated exclusively to SPI TFT rendering, XPT2046 resistive touch polling, 500 ms live status indicator blinking, and 1-second clock/astronomy animations.
* **Low-RAM Streaming Parsers:** Custom `HttpBodyStream` decodes `Transfer-Encoding: chunked` HTTP/1.1 responses on the fly into `ArduinoJson` filters and sliding XML/HTML windows using under 8 KB of SRAM.

---

## Hardware & Wiring

### Bill of Materials
* **Microcontroller:** ESP32 DevKit V1 (30-pin or 38-pin)
* **Display:** 2.8-inch SPI TFT LCD Module (`240x320`, `ILI9341` driver + `XPT2046` touch controller)
* **Enclosure:** Custom 2-piece snap/screw-fit housing (`enclosure.f3d` / `.stl` files) printed in PLA/PETG

### SPI Pinout

| ILI9341 / XPT2046 Pin | ESP32 GPIO | Function |
| :--- | :--- | :--- |
| `VCC` / `LED` | `3.3V` | Power & Backlight |
| `GND` | `GND` | Common Ground |
| `SCK` / `T_CLK` | `GPIO 18` | Hardware VSPI Clock |
| `SDI (MOSI)` / `T_DIN` | `GPIO 23` | Hardware VSPI MOSI |
| `SDO (MISO)` / `T_DO` | `GPIO 19` | Hardware VSPI MISO |
| `TFT_CS` | `GPIO 15` | Display Chip Select |
| `TFT_DC` | `GPIO 2` | Data / Command |
| `TFT_RST` | `GPIO 4` | Display Reset |
| `TOUCH_CS` (`T_CS`) | `GPIO 21` | Touchscreen Chip Select |

---

## Installation & Setup

1. **Install Required Libraries** in Arduino IDE (`Sketch -> Include Library -> Manage Libraries`):
   * `TFT_eSPI` by Bodmer
   * `ArduinoJson` by Benoit Blanchon (v7.x)
2. **Configure `TFT_eSPI`:**
   * Copy `User_Setup.h` from this repository into your `Documents/Arduino/libraries/TFT_eSPI/` directory (replacing the default `User_Setup.h`).
3. **Add Your Credentials:**
   * Duplicate `config.example.h` and rename the copy to `config.h`.
   * Enter your Wi-Fi credentials, city name, coordinates, and free [OpenWeatherMap API Key](https://openweathermap.org/api).
4. **Flash Firmware:**
   * Open `ESP32-Smart-Desktop-Dashboard.ino`, select **ESP32 Dev Module** (`115200` baud), and click **Upload**.

---

## Author

**Kartik Badrhan**  
GitHub: [@Kartikbadrhan45](https://github.com/Kartikbadrhan45)

## License

Released under the [MIT License](LICENSE).
