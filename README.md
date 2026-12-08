<div align="center">

<img src="docs/images/hero.svg" alt="TrachBreeze animated banner" width="100%">

<br>

[![Platform](https://img.shields.io/badge/ESP32-edge%20computing-0F9D8F?style=for-the-badge&logo=espressif&logoColor=white)](https://www.espressif.com/)
[![PlatformIO](https://img.shields.io/badge/PlatformIO-Arduino-E08A00?style=for-the-badge&logo=platformio&logoColor=white)](https://platformio.org/)
[![ML](https://img.shields.io/badge/ML-scikit--learn-2E9E5B?style=for-the-badge&logo=scikitlearn&logoColor=white)](#-machine-learning-pipeline)
[![License](https://img.shields.io/badge/license-MIT-7AA7FF?style=for-the-badge)](LICENSE)
[![Article](https://img.shields.io/badge/Medium-article%20coming%20soon-12100E?style=for-the-badge&logo=medium&logoColor=white)](#-article)
[![Not a medical device](https://img.shields.io/badge/medical%20device-no-555?style=for-the-badge)](#%EF%B8%8F-disclaimer)

### A low-cost IoT sensor-fusion system that watches the air at a tracheostomy and warns a caregiver when conditions turn unfavourable for the airway

**[Overview](#-overview)** · **[How it works](#%EF%B8%8F-how-it-works)** · **[Live demo](#-live-demo)** · **[Hardware](#-hardware)** · **[Quick start](#-quick-start)** · **[ML](#-machine-learning-pipeline)** · **[Article](#-article)** · **[Roadmap](#%EF%B8%8F-roadmap)**

</div>

---

## 📌 Overview

The nose normally **warms, humidifies and filters** the air we breathe. A tracheostomy bypasses it, so cold, dry or polluted air reaches the airway directly. At home, caregivers have no simple way to *see* the conditions right at the stoma.

**TrachBreeze** closes that gap. It measures the microclimate around the stoma, decides a risk level **on the device itself** (no cloud), and alerts the caregiver through a screen, LEDs, a buzzer and a phone dashboard served from its own WiFi hotspot.

<p align="center">
  <img src="docs/images/airflow.png" width="780" alt="Normal breathing versus a tracheostomy: the nose is bypassed">
</p>

<table>
<tr>
<td width="25%" align="center">🌡️<br><b>Sense</b><br><sub>stoma temperature + humidity, room reference, air quality</sub></td>
<td width="25%" align="center">🧠<br><b>Decide</b><br><sub>SAFE / CAUTION / DANGER on the ESP32, no cloud</sub></td>
<td width="25%" align="center">🔔<br><b>Alert</b><br><sub>TFT screen, LEDs, buzzer, phone dashboard</sub></td>
<td width="25%" align="center">📶<br><b>Offline</b><br><sub>own WiFi hotspot, works with no internet</sub></td>
</tr>
</table>

### ✨ Highlights

- 🔬 **Sensor fusion:** SHT21 (stoma) + DHT22 (room) + MQ-135 (air quality)
- ⚡ **Edge-first:** every decision runs on the ESP32; no data leaves the room
- 📱 **Phone dashboard** on the device's own hotspot, refreshed every 2 s
- 🛡️ **Fail-loud design:** sensor-fault detection instead of silently wrong numbers
- 💾 **CSV logging** to a microSD card for later analysis
- 🤖 **ML pipeline** comparing SVM, Random Forest, Decision Tree and KNN for edge deployment
- 🧰 **Reproducible build:** all libraries bundled, PlatformIO ready

---

## ⚙️ How it works

<p align="center"><img src="docs/images/pipeline.svg" width="100%" alt="Animated data flow from sensors to the ESP32 to alerts"></p>

The ESP32 samples every **10 seconds**, averages the analog channel over 8 reads, computes stoma-versus-room features, applies the risk rules and fans the result out to every output at once.

### 🚦 Risk engine

<p align="center"><img src="docs/images/risk_levels.svg" width="860" alt="Animated risk levels"></p>

| Level | Condition (any one) | Alert |
|---|---|---|
| 🟢 **SAFE** | readings in the comfort range | green LED |
| 🟡 **CAUTION** | temp < 22 °C **or** RH < 40 % **or** MQ-135 raw > 400 | yellow LED + short beep |
| 🔴 **DANGER** | temp < 20 °C **or** RH < 35 % **or** MQ-135 raw > 500 | red LED + alarm |

> Thresholds are starting values to be calibrated with real readings, especially the MQ-135, whose raw value depends on the module, its warm-up time and the voltage divider.

**Also in the firmware:** `SENSOR ERR` fault state, SPI chip-select handling for the shared TFT + SD bus, reduced WiFi TX power for stable supply current, and a night-time rule that uses the phone's clock (synced when the dashboard opens).

---

## 🎬 Live demo

<p align="center">
  <img src="docs/images/live_demo_simulated.gif" width="720" alt="Animated demo of the dashboard and device screen going from SAFE to DANGER and back (simulated scenario)">
  <br><sub>Animated walkthrough with a <b>simulated scenario</b>: a window opens, the air turns cold and dry, smoke appears, then conditions recover.</sub>
</p>

<p align="center">
  <img src="docs/images/prototype_breadboard.png" height="300" alt="Real prototype on a breadboard">
  <br><sub>The working prototype on a breadboard.</sub>
</p>

---

## 🔧 Hardware

| # | Part | Role |
|---|---|---|
| 1 | ESP32 DevKit | controller + WiFi |
| 2 | SHT21 / GY-21 (I²C) | stoma temperature + humidity |
| 3 | DHT22 | room reference |
| 4 | MQ-135 | air-quality (gas) sensor, analog |
| 5 | ST7735 1.8" TFT (SPI) | status display |
| 6 | microSD module | data logging |
| 7 | 3 LEDs + 3 × 330 Ω, buzzer | local alerts |
| 8 | 3 × 10 kΩ | MQ-135 voltage divider |
| 9 | 470–1000 µF / 16 V capacitor | supply stability (VIN–GND) |

<details>
<summary><b>📍 Pin map (click to expand)</b></summary>

| Part | Pin | ESP32 |
|---|---|---|
| **SHT21** | VIN / GND / SDA / SCL | 3V3 / GND / GPIO21 / GPIO22 |
| **DHT22** | VCC / DATA / GND | 3V3 / GPIO4 / GND |
| **MQ-135** | VCC / GND / AO | VIN (5 V) / GND / **divider → GPIO34** |
| **TFT ST7735** | VCC / GND / SCK / MOSI(SDA) / DC(RS) / RST / CS | 3V3 / GND / 18 / 23 / 16 / 17 / 15 |
| **SD module** | VCC / GND / SCK / MOSI / MISO / CS | 5 V* / GND / 18 / 23 / 19 / 5 |
| **LEDs** | green / yellow / red (via 330 Ω) | GPIO25 / GPIO26 / GPIO27 |
| **Buzzer** | (+) / (−) | GPIO14 / GND |

\* Only for SD modules with an onboard 3.3 V regulator; otherwise use 3V3.

</details>

### 🔌 MQ-135 voltage divider (5 V → 3.3 V)

The sensor output can reach 5 V while an ESP32 ADC pin tolerates 3.3 V:

$$V_{out} = 5\,\text{V}\times\frac{R_2+R_3}{R_1+R_2+R_3} = 5\,\text{V}\times\frac{20\,\text{k}\Omega}{30\,\text{k}\Omega}\approx 3.33\,\text{V}$$

`AO ──[R1 10k]──┬── GPIO34` &nbsp;·&nbsp; `GPIO34 ──[R2 10k]──[R3 10k]── GND`

<p align="center"><img src="docs/images/divider_breadboard.png" width="520" alt="Breadboard wiring of the three-resistor divider"></p>

---

## 🚀 Quick start

**1. Requirements:** [VS Code](https://code.visualstudio.com/) + **PlatformIO IDE**, an ESP32 DevKit and a data-capable USB cable. All libraries are bundled in `lib/`.

**2. Build and upload**
```bash
git clone https://github.com/YOUR-USERNAME/trachbreeze.git
cd trachbreeze
pio run                 # build
pio run -t upload       # upload (hold BOOT if it says "Connecting...")
pio device monitor      # serial monitor, 115200 baud
```

**3. Open the dashboard**
1. Join the WiFi **`TrachBreeze`** (password **`breeze12345`**)
2. If the phone says "no internet", choose *stay connected*
3. Browse to **http://192.168.4.1**

**4. Read the boot log.** Every device reports `OK` or `FAILED`, so you can see exactly which module or wire to check:
```text
SHT21: OK (I2C 0x40)   DHT22: OK   MQ-135: OK   TFT ST7735: OK   [DASH] Web server running!
```

<details>
<summary><b>🛠️ Troubleshooting</b></summary>

| Symptom | Fix |
|---|---|
| `Brownout detector was triggered` | use a good USB cable or a 5 V 2 A charger, add a 470–1000 µF capacitor across VIN–GND, connect peripherals one by one (MQ-135 last) |
| A device prints `FAILED` at boot | re-check its row in the pin map; keep jumper wires short and firmly seated |
| TFT white or blank | check RST / CS / DC and 3V3; try `INITR_GREENTAB` in `initDisplay()` |
| LEDs do not light | polarity (long leg toward the resistor), 330 Ω in series, common GND, pins 25 / 26 / 27 |
| PlatformIO `arduinoq ... windows_amd64` | delete `.pio`, run `pio platform uninstall arduinoq` then `pio upgrade` |

</details>

---

## 🤖 Machine learning pipeline

The [`ml/`](ml) folder contains a reproducible pipeline: a **simulated** 7-day data generator (daily cycles, window-open, humidifier and cooking events, sensor noise, ~8 % label noise), feature engineering (stoma–room deltas, rolling means, 10-minute trends), and a model comparison with a **temporal** 70 / 15 / 15 split.

```bash
cd ml && pip install -r requirements.txt && python synthetic_ml_pipeline.py
```

| Model | Accuracy | F1 (macro) | DANGER recall |
|---|---|---|---|
| **SVM (RBF)** | 0.813 | **0.699** | **0.596** |
| Random Forest | 0.812 | 0.670 | 0.472 |
| Decision Tree | 0.796 | 0.661 | 0.539 |
| KNN (k = 5) | 0.835 | 0.595 | 0.326 |
| Threshold rule (baseline) | 0.795 | 0.481 | 0.247 |

<p align="center"><img src="docs/images/model_comparison.png" width="600" alt="Model comparison"></p>

> The dataset is **simulated** (clearly labelled `SYNTHETIC`), so these numbers validate the pipeline, not real-world accuracy. For the ESP32, a **Decision Tree or a small Random Forest** is the practical edge choice (small and fast). Swap `generate()` for real logged CSV data when available.

---

## 📝 Article

<table>
<tr>
<td width="72%">

### TrachBreeze: An Edge-Computing Airway Microclimate Monitor Built on the ESP32

The full story: why the air at a tracheostomy matters, the system design, the firmware, the ML pipeline, the engineering lessons and the roadmap.

<!-- PUBLISH STEP: replace the # in the line below with your Medium link -->
**[📖 Read on Medium →](#)** *(publishing soon)*

</td>
<td width="28%" align="center">

✍️<br><sub>Deep dive</sub><br><b>~12 min read</b>

</td>
</tr>
</table>

---

## 📊 Project status

| Area | Status |
|---|---|
| Firmware (sensing, risk engine, TFT, dashboard) | ✅ working prototype |
| Sensor fusion: SHT21 + DHT22 + MQ-135 | ✅ bench-tested |
| Phone dashboard over own WiFi hotspot | ✅ working |
| ML pipeline and model comparison | ✅ complete (simulated data) |
| microSD logging, LED + buzzer alerts | 🔧 implemented, hardware verification ongoing |
| Real-world data collection | ⏳ planned |
| On-device ML deployment | ⏳ planned |

---

## 🗺️ Roadmap

```mermaid
flowchart LR
    P1["🔩 Phase 1<br/>Hardware reliability"] --> P2["📡 Phase 2<br/>Sensing & data"]
    P2 --> P3["🧠 Phase 3<br/>Edge ML"]
    P3 --> P4["📦 Phase 4<br/>Product"]
    style P1 fill:#0F9D8F,color:#fff,stroke:#0F9D8F
    style P2 fill:#E08A00,color:#fff,stroke:#E08A00
    style P3 fill:#2E9E5B,color:#fff,stroke:#2E9E5B
    style P4 fill:#7AA7FF,color:#fff,stroke:#7AA7FF
```

### 🔩 Phase 1: Hardware reliability `▰▰▰▱▱▱▱▱▱▱`
- [x] Stable supply tactics (capacitor, WiFi TX power, staged bring-up)
- [x] Per-device boot self-check with OK / FAILED reporting
- [ ] Upgrade the stoma sensor to a high-accuracy digital sensor (**SHT31 / SHT41** or **BME280**) with on-board I²C pull-ups
- [ ] Proper power design: regulator with headroom, bulk capacitors, optional Li-ion battery + charger + boost converter
- [ ] Move from breadboard to a soldered board, then a custom **PCB**
- [ ] Validate SD logging and LED / buzzer alerts on the final wiring

### 📡 Phase 2: Sensing and data `▰▰▱▱▱▱▱▱▱▱`
- [x] Simulated 7-day dataset and feature pipeline
- [ ] Calibrate the MQ-135 (warm-up, clean-air baseline) or add a digital VOC sensor (**SGP40 / ENS160**)
- [ ] Real-time clock (**DS3231**) for true timestamps and a phone-independent night rule
- [ ] Collect real recordings with proper approval and clinical input, then retrain and compare

### 🧠 Phase 3: Edge ML `▰▱▱▱▱▱▱▱▱▱`
- [x] Four-model comparison with a temporal split
- [ ] Export the best tree model to C (**emlearn**) and run it beside the rule engine
- [ ] Trend-based early warning (falling humidity, rising pollution)
- [ ] Unit tests for the risk logic

### 📦 Phase 4: Product `▱▱▱▱▱▱▱▱▱▱`
- [ ] Compact bedside / wearable enclosure
- [ ] BLE or MQTT caregiver notifications and OTA firmware updates
- [ ] Low-power mode with measured battery life
- [ ] Caregiver feedback sessions and usability testing

---

## 🗂️ Repository structure

<details>
<summary>Show structure</summary>

```text
trachbreeze/
├── platformio.ini              # PlatformIO config (ESP32, Arduino)
├── src/main.cpp                # firmware: sensors, risk engine, TFT, SD, WiFi dashboard
├── lib/                        # bundled libraries (SHT2x, DHT, Adafruit GFX / ST7735 / BusIO / Sensor)
├── ml/
│   ├── synthetic_ml_pipeline.py        # data generator + model comparison
│   ├── SYNTHETIC_trach_data.csv        # simulated dataset
│   ├── SYNTHETIC_model_comparison.csv
│   └── figures/                        # result plots
├── docs/
│   ├── images/                 # animated banner, diagrams, demo GIF
│   └── GITHUB_UPLOAD_GUIDE.md
├── LICENSE
└── .gitignore
```

</details>

---

## ⚠️ Disclaimer

**TrachBreeze is a monitoring and early-warning system prototype. It is NOT a medical device, is not certified, and must not be used for diagnosis, treatment, or as a substitute for professional medical care or clinical monitoring.** Thresholds are unvalidated.

## 🤝 Contributing
Issues and pull requests are welcome: sensor alternatives, calibration data, power design, clinical feedback.

## 📜 License
Released under the **MIT License** ([LICENSE](LICENSE)). Bundled libraries in `lib/` keep their own licenses.

## 🙏 Acknowledgements
[PlatformIO](https://platformio.org/) · [Arduino-ESP32](https://github.com/espressif/arduino-esp32) · [Adafruit GFX / ST7735 / BusIO / Unified Sensor](https://github.com/adafruit) · [DHT sensor library](https://github.com/adafruit/DHT-sensor-library) · [Rob Tillaart's SHT2x](https://github.com/RobTillaart/SHT2x) · [scikit-learn](https://scikit-learn.org/)

<br>

<div align="center">

**Rafiul Islam** · IoT & Robotics Engineering, University of Frontier Technology, Bangladesh (UFTB)
📧 rafuulislam2004@gmail.com

<img src="docs/images/footer.svg" width="100%" alt="Developed by Rafi">

</div>
