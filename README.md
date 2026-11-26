<div align="center">

<img src="docs/images/banner.png" alt="TrachBreeze banner: circuit traces and airflow lines flowing into an ESP32 chip" width="100%">

# 🫁 TrachBreeze

## A Low-Cost IoT Sensor Fusion airway microclimate monitor System for Predicting mucus-plugging risk from stoma-level temperature, humidity and air quality — built on ESP32 with on-device machine learning. A Edge-AI microclimate guardian for tracheostomy patients 

*Gentle, well-conditioned air for every breath.*

[![Platform](https://img.shields.io/badge/platform-ESP32-0F9D8F?style=for-the-badge&logo=espressif&logoColor=white)](https://www.espressif.com/)
[![Framework](https://img.shields.io/badge/framework-Arduino%20%2B%20PlatformIO-E08A00?style=for-the-badge&logo=platformio&logoColor=white)](https://platformio.org/)
[![License](https://img.shields.io/badge/license-MIT-2E9E5B?style=for-the-badge)](LICENSE)
[![Status](https://img.shields.io/badge/status-prototype-C0392B?style=for-the-badge)](#-project-status)
[![Not a medical device](https://img.shields.io/badge/medical%20device-NO-555?style=for-the-badge)](#-disclaimer)

**Sense** the air at the stoma &nbsp;•&nbsp; **Think** on the device &nbsp;•&nbsp; **Alert** locally and on a phone, no internet needed

[Overview](#-overview) · [How it works](#-how-it-works) · [Hardware](#-hardware) · [Quick start](#-quick-start) · [ML](#-machine-learning-pipeline) · [Status](#-project-status) · [Roadmap](#-roadmap)

</div>

---

## 📌 Overview

A tracheostomy bypasses the nose, so inhaled air is no longer **warmed, humidified or filtered**. Cold, dry or polluted air can irritate the airway, yet home care has no simple way to see the conditions right at the stoma.

**TrachBreeze** is a small ESP32 device that measures temperature, humidity and air quality near the stoma, decides a risk level **on the device** (no cloud), and warns the caregiver through an on-device screen, LEDs, a buzzer and a phone dashboard served from its own WiFi hotspot.

| | |
|---|---|
| 🌡️ **Measures** | stoma temperature + humidity (SHT21), room reference (DHT22), air quality (MQ-135) |
| 🧠 **Decides** | 3 risk levels (SAFE / CAUTION / DANGER) from thresholds, on the ESP32 |
| 🔔 **Alerts** | 1.8" TFT, green / yellow / red LEDs, buzzer, phone dashboard |
| 💾 **Logs** | CSV on a microSD card |
| 📶 **Connectivity** | own WiFi hotspot, works with **no internet** |

<p align="center">
  <img src="docs/images/dashboard_safe_concept.png" height="260" alt="Phone dashboard, SAFE (concept mock-up)">
  <img src="docs/images/dashboard_danger_concept.png" height="260" alt="Phone dashboard, DANGER (concept mock-up)">
  <img src="docs/images/device_danger_concept.png" height="260" alt="Device TFT and LEDs, DANGER (concept mock-up)">
</p>
<p align="center"><sub>Concept mock-ups with <b>simulated</b> values (not fully on real patient data).</sub></p>

---

## ⚙️ How it works

```mermaid
flowchart LR
    subgraph SENSE["1 · SENSE"]
      A["SHT21<br/>stoma temp + RH"]
      B["DHT22<br/>room reference"]
      C["MQ-135<br/>air quality"]
    end
    subgraph THINK["2 · THINK (ESP32)"]
      D["10 s sampling<br/>8x ADC averaging"]
      E["Feature engineering"]
      F{"Risk rules"}
    end
    subgraph ALERT["3 · ALERT"]
      G["TFT screen"]
      H["LEDs + buzzer"]
      I["WiFi dashboard<br/>192.168.4.1"]
      J[("microSD CSV")]
    end
    A --> D
    B --> D
    C --> D
    D --> E --> F
    F --> G
    F --> H
    F --> I
    F --> J
```

### Risk levels (rule based)

| Level | Condition (any one) | Alert |
|---|---|---|
| 🟢 **SAFE** | all readings in the comfort range | green LED |
| 🟡 **CAUTION** | temp < 22 °C, **or** RH < 40 %, **or** MQ-135 raw > 400 (also used when the SHT21 faults) | yellow LED + short beep |
| 🔴 **DANGER** | temp < 20 °C, **or** RH < 35 %, **or** MQ-135 raw > 500 | red LED + alarm |

> ⚠️ These thresholds are **starting values** and must be calibrated with real measurements (especially the MQ-135, whose raw value depends on the module, warm-up time and the voltage divider).

Other firmware features: sensor-fault detection (`SENSOR ERR` instead of a wrong risk), 8-sample ADC averaging, SPI chip-select handling for the shared TFT + SD bus, lowered WiFi TX power to reduce current spikes, and a night-time rule using the phone's clock (synced when the dashboard opens).

---

## 🔧 Hardware

| # | Part | Role |
|---|---|---|
| 1 | ESP32 DevKit (30/38-pin) | controller + WiFi |
| 2 | SHT21 / GY-21 (I²C) | stoma temperature + humidity |
| 3 | DHT22 | room reference temperature + humidity |
| 4 | MQ-135 | air-quality (gas) sensor, analog |
| 5 | ST7735 1.8" TFT (SPI) | status display |
| 6 | microSD module | data logging |
| 7 | 3 LEDs + 3 × 330 Ω, buzzer | local alerts |
| 8 | 3 × 10 kΩ | voltage divider for the MQ-135 output |
| 9 | 470–1000 µF / 16 V capacitor | across VIN–GND, power stability |

### Pin map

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

### MQ-135 voltage divider (5 V → 3.3 V)

The MQ-135 analog output can reach 5 V but the ESP32 ADC pin tolerates 3.3 V.

$$V_{out} = 5\,\text{V}\times\frac{R_2+R_3}{R_1+R_2+R_3} = 5\,\text{V}\times\frac{20\,\text{k}\Omega}{30\,\text{k}\Omega}\approx 3.33\,\text{V}$$

`AO ──[R1 10k]──┬── GPIO34` &nbsp;&nbsp; `GPIO34 ──[R2 10k]──[R3 10k]── GND`

<p align="center"><img src="docs/images/divider_breadboard.png" width="560" alt="Breadboard wiring of the voltage divider"></p>

> Tip: a **10 kΩ + 10 kΩ** divider (2.5 V max) is safer for the ADC than 3.33 V. If you change it, recalibrate the MQ-135 thresholds.

<p align="center"><img src="docs/images/prototype_breadboard.png" height="320" alt="Real breadboard prototype"><br><sub>Real prototype on a breadboard.</sub></p>

---

## 🚀 Quick start

### 1. Requirements
- [VS Code](https://code.visualstudio.com/) + the **PlatformIO IDE** extension
- ESP32 DevKit and a **data-capable** USB cable
- Internet on the first build (downloads the ESP32 platform; all libraries are already bundled in `lib/`)

### 2. Build and upload
```bash
git clone https://github.com/YOUR-USERNAME/trachbreeze.git
cd trachbreeze
pio run                 # build
pio run -t upload       # upload (hold BOOT if it says "Connecting...")
pio device monitor      # serial monitor, 115200 baud
```
Or in VS Code: open the folder → **Build** (✓) → **Upload** (→) → **Serial Monitor** (plug icon).

### 3. Phone dashboard
1. Connect the phone to WiFi **`TrachBreeze`** (password **`breeze12345`**).
2. If the phone says "no internet", choose *stay connected*.
3. Open **http://192.168.4.1** (plain `http`).

The page shows the risk card and live values, refreshed every 2 s. Opening it also syncs the phone clock to the device.

### 4. Read the boot log
Each device prints `OK` or `FAILED` at start-up, which tells you exactly which wire to check:
```
SHT21: OK (I2C 0x40)      DHT22: OK      MQ-135: OK
TFT ST7735: OK            SD Card: OK    [DASH] Web server running!
```

### Troubleshooting
| Symptom | Likely cause / fix |
|---|---|
| `Brownout detector was triggered` | weak USB cable/port, too much load. Use a good cable or a 5 V 2 A charger, add a 470–1000 µF capacitor across VIN–GND, connect peripherals one by one (MQ-135 last) |
| `SHT21: NOT FOUND` | check SDA=21, SCL=22, VIN=3V3, GND; replace the jumper wires; try swapping SDA/SCL; keep I²C wires short |
| TFT white or blank | check RST/CS/DC wires and 3V3; try `INITR_GREENTAB` in `initDisplay()` |
| `SD Card: FAILED` | FAT32 card, fully inserted, CS=GPIO5, MISO=GPIO19, correct module voltage; the device works without SD |
| PlatformIO `arduinoq ... windows_amd64` | delete `.pio`, run `pio platform list`, `pio platform uninstall arduinoq`, `pio upgrade` |
| LEDs never light | LED polarity (long leg to the resistor side), 330 Ω in series, common GND, pins 25/26/27 |

---

## 🤖 Machine learning pipeline

> ⚠️ **All numbers in this section come from a SIMULATED dataset** (no patient data was collected yet). They validate the *pipeline*, not real-world accuracy.

The folder [`ml/`](ml) contains a generator and training script that:

1. simulates 7 days of stoma/room climate (daily cycles, window-open, humidifier and cooking events, sensor noise, ~8 % label noise),
2. builds features (stoma–room deltas, rolling means, 10-minute trends),
3. trains and compares four models plus the fixed-threshold rule, using a **temporal** 70/15/15 split.

```bash
cd ml
pip install -r requirements.txt
python synthetic_ml_pipeline.py
```

| Model (simulated test set) | Accuracy | F1 (macro) | DANGER recall |
|---|---|---|---|
| **SVM (RBF)** | 0.813 | **0.699** | **0.596** |
| Random Forest | 0.812 | 0.670 | 0.472 |
| Decision Tree | 0.796 | 0.661 | 0.539 |
| KNN (k = 5) | 0.835 | 0.595 | 0.326 |
| Threshold rule (baseline) | 0.795 | 0.481 | 0.247 |

<p align="center"><img src="ml/figures/SYNTHETIC_fig2_model_comparison.png" width="620" alt="Model comparison on simulated data"></p>

**Edge choice:** a Decision Tree or a small Random Forest (≈ 40 trees, depth 8) is small and fast enough for the ESP32. The firmware currently uses the **rule-based thresholds**; the model is trained offline and **not yet deployed** on the device.

Because the simulator uses the same kind of signals as the labels, an ML advantage here is a property of the simulation, not clinical evidence. Replace `generate()` with real logged CSV data when available.

---

## 📊 Project status

| Component | Status | Note |
|---|---|---|
| Firmware build (PlatformIO) | ✅ builds and uploads | |
| DHT22 | ✅ reads | verified in the last bench session |
| MQ-135 | ✅ reads | thresholds **not calibrated** |
| TFT display | ✅ works | |
| WiFi hotspot + phone dashboard | ✅ works | |
| **SHT21 (I²C 0x40)** | ❌ **not detected in the last session** | worked in earlier tests; firmware correctly reports `SENSOR FAULT` |
| microSD logging | ⚠️ card mount failed in the last session | |
| LEDs / buzzer | ⚠️ under debugging | wiring check needed |
| Real patient data | ⏳ not collected | needs access / approval |
| On-device ML | ⏳ not deployed | |

---

## 🗺️ Roadmap

**Hardware reliability (next)**
- [ ] Replace the SHT21 breakout with a more robust sensor (**SHT31 / SHT41**, or **BME280**) and add on-board I²C pull-ups
- [ ] Add an I²C scanner self-test to the boot sequence
- [ ] Clean power design: 5 V → 3.3 V regulator with enough current, bulk capacitors, optional Li-ion battery + charger (TP4056) and boost converter
- [ ] Move from breadboard jumpers to a soldered perfboard, then a custom **PCB**
- [ ] Put the SD card and TFT on separate chip-selects with tested wiring, or drop the SD in favour of flash logging

**Sensing and data**
- [ ] Calibrate the MQ-135 (warm-up, clean-air baseline, ppm curve) or move to a digital VOC sensor (**SGP40 / ENS160**)
- [ ] Add a real-time clock (**DS3231**) so logs have real timestamps without the phone
- [ ] Collect real data with ethics approval and clinical advice, then retrain and compare models

**Software**
- [ ] Export the best tree model to C (e.g. **emlearn**) and run it on the ESP32
- [ ] Trend-based early warning (falling humidity, rising pollution)
- [ ] BLE or MQTT alerts to a caregiver phone, OTA firmware updates
- [ ] Unit tests for the risk logic

**Product**
- [ ] Compact wearable / bedside enclosure
- [ ] Low-power mode and battery-life measurement

---

## 🗂️ Repository structure

```text
trachbreeze/
├── platformio.ini            # PlatformIO config (ESP32, Arduino)
├── src/main.cpp              # firmware: sensors, risk logic, TFT, SD, WiFi dashboard
├── lib/                      # bundled libraries (SHT2x, DHT, Adafruit GFX/ST7735/BusIO/Sensor)
├── ml/
│   ├── synthetic_ml_pipeline.py     # simulated-data generator + model comparison
│   ├── SYNTHETIC_trach_data.csv     # simulated dataset
│   ├── SYNTHETIC_model_comparison.csv
│   └── figures/                     # result plots
├── docs/
│   ├── images/
│   
├── LICENSE
└── .gitignore
```

---

## ⚠️ Disclaimer

**TrachBreeze is an educational prototype. It is NOT a medical device, is not certified, and must not be used for diagnosis, treatment or as a substitute for professional medical care or clinical monitoring.** Thresholds are unvalidated. Never rely on it for patient safety.

## 🤝 Contributing
Issues and pull requests are welcome, especially: sensor alternatives, calibration data, power design and clinical feedback.

## 📜 License
Released under the **MIT License** (see [LICENSE](LICENSE)). Bundled libraries in `lib/` keep their own licenses.

## 🙏 Acknowledgements
[PlatformIO](https://platformio.org/) · [Arduino-ESP32](https://github.com/espressif/arduino-esp32) · [Adafruit GFX / ST7735 / BusIO / Unified Sensor](https://github.com/adafruit) · [DHT sensor library](https://github.com/adafruit/DHT-sensor-library) · [Rob Tillaart's SHT2x](https://github.com/RobTillaart/SHT2x) · scikit-learn

## 👤 Developed By
**Rafiul Islam** · IoT & Robotics Engineering, University of Frontier Technology, Bangladesh (UFTB)  
Contact: rafuulislam2004@gmail.com

<div align="center"><sub>Made with care for easier breathing. 🫁</sub></div>
