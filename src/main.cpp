/**
 * TrachBreeze - Airway Microclimate Monitor
 * Hardware: ESP32 DevKit + SHT21 + DHT22 + MQ-135 + ST7735 TFT + SD + LEDs + buzzer
 * Includes the WiFi dashboard (hotspot "TrachBreeze", open http://192.168.4.1)
 * NOTE: the risk level is a rule-based threshold (predictRiskThreshold). The
 * 19-element features[] array is computed for the ML pipeline/logging but is
 * not fed to a model in this firmware.
 */

#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <WebServer.h>

#include <SHT2x.h>              
#include <DHT.h>                // Adafruit
#include <Adafruit_GFX.h>       // Adafruit
#include <Adafruit_ST7735.h>    // Adafruit ST7735

#define SDA_PIN         21
#define SCL_PIN         22


#define DHT_PIN         4
#define DHT_TYPE        DHT22     
#define MQ135_PIN       34


#define SPI_MOSI        23
#define SPI_MISO        19
#define SPI_SCK         18

#define TFT_CS          15
#define TFT_DC          16
#define TFT_RST         17

#define SD_CS_PIN       5

#define LED_GREEN       25
#define LED_YELLOW      26
#define LED_RED         27
#define BUZZER_PIN      14

#define TFT_WIDTH       128
#define TFT_HEIGHT      160
#define ST7735_INIT_OPTION  INITR_BLACKTAB

#define SAMPLE_INTERVAL_MS      10000
#define DISPLAY_REFRESH_MS      1000


#define TEMP_DANGER_LOW         20.0
#define HUM_DANGER_LOW          35.0
#define MQ_DANGER_HIGH          500
#define TEMP_CAUTION_LOW        22.0
#define HUM_CAUTION_LOW         40.0
#define MQ_CAUTION_HIGH         400

#define RISK_SAFE       0
#define RISK_CAUTION    1
#define RISK_DANGER     2

#define SENSOR_FAIL_LIMIT   3    
#define MQ135_SAMPLES       8     
// NOTE: MQ_CAUTION_HIGH / MQ_DANGER_HIGH (above) are RAW ADC values seen AFTER the
// voltage divider (reads ~2/3 of the real AO level). Calibrate them from your own
// Serial readings in clean air, otherwise the device can sit in CAUTION/DANGER.

#define COLOR_BLACK     0x0000
#define COLOR_WHITE     0xFFFF
#define COLOR_RED       0xF800
#define COLOR_GREEN     0x07E0
#define COLOR_YELLOW    0xFFE0
#define COLOR_ORANGE    0xFC00
#define COLOR_CYAN      0x07FF
#define COLOR_MAGENTA   0xF81F
#define COLOR_GRAY      0x8410
#define COLOR_DARKGREEN 0x03E0
#define COLOR_DARKRED   0x8800

SHT2x sht21;                    
DHT dht(DHT_PIN, DHT_TYPE);   
Adafruit_ST7735 display = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

typedef struct {
    float sht21_temp;        
    float sht21_hum;             
    float dht22_temp;             
    float dht22_hum;             
    int   mq135_raw;
    float temp_delta;
    float hum_delta;
    int   risk_level;
    unsigned long timestamp;
} SensorData;

SensorData currentData;

#define NUM_FEATURES    19
float features[NUM_FEATURES];
float feature_min[NUM_FEATURES];
float feature_max[NUM_FEATURES];

#define ROLLING_WINDOW  60
float rolling_temp_buf[ROLLING_WINDOW];
float rolling_hum_buf[ROLLING_WINDOW];
float rolling_mq_buf[ROLLING_WINDOW];
int rolling_idx = 0;
bool rolling_full = false;

float prev_stoma_temp = 0;
float prev_stoma_hum = 0;

File logFile;
bool sdAvailable = false;

unsigned long lastSampleTime = 0;
unsigned long lastDisplayTime = 0;
int sampleCount = 0;

bool hasFirstSample = false;
bool shtEverOk = false;
bool dhtEverOk = false;
bool sensorFault = false;
uint8_t shtFailCount = 0;

bool timeSynced = false;
unsigned long clockBaseSec = 0;
unsigned long clockBaseMillis = 0;

void initSensors();
void initDisplay();
void initSD();
void initAlerts();
bool readSHT21();              
bool readDHT22();         
void readMQ135();
void computeFeatures();
void updateRollingBuffers();
int predictRiskThreshold();
void updateAlerts(int risk);
void updateDisplay();
void drawSafeScreen();
void drawCautionScreen();
void drawDangerScreen();
void drawFaultScreen();
int  currentHour();
bool i2cDevicePresent(uint8_t addr);
void setupDashboard();
void handleDashboard();
void logToSD();
void logToSerial();
void buzzerPattern(int risk);
void loadScalerParams();
float normalize(float value, float min_val, float max_val);

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 3000);

    Serial.println("\n========================================");
    Serial.println("  TrachBreeze - Airway Microclimate Monitor");
    Serial.println("  [v1: SHT21 + DHT22 + TFT + Dashboard]");
    Serial.println("  Post-Tracheostomy Airway Monitor");
    Serial.println("========================================\n");


    pinMode(SD_CS_PIN, OUTPUT);  digitalWrite(SD_CS_PIN, HIGH);
    pinMode(TFT_CS, OUTPUT);     digitalWrite(TFT_CS, HIGH);

    Wire.begin(SDA_PIN, SCL_PIN);
    SPI.begin(SPI_SCK, SPI_MISO, SPI_MOSI);

    initSensors();
    initDisplay();
    initSD();
    initAlerts();
    loadScalerParams();

    for (int i = 0; i < ROLLING_WINDOW; i++) {
        rolling_temp_buf[i] = 0;
        rolling_hum_buf[i] = 0;
        rolling_mq_buf[i] = 0;
    }


    digitalWrite(LED_GREEN, HIGH);
    digitalWrite(LED_YELLOW, HIGH);
    digitalWrite(LED_RED, HIGH);
    tone(BUZZER_PIN, 1000, 200);
    delay(500);
    digitalWrite(LED_GREEN, LOW);
    digitalWrite(LED_YELLOW, LOW);
    digitalWrite(LED_RED, LOW);


    delay(300);
    setupDashboard();

    Serial.println("\n[System Ready] Starting monitoring...\n");

    lastSampleTime = millis() - SAMPLE_INTERVAL_MS;
}

void loop() {
    unsigned long now = millis();

    if (now - lastSampleTime >= SAMPLE_INTERVAL_MS) {
        lastSampleTime = now;
        sampleCount++;

        Serial.println("\n--- Sample #" + String(sampleCount) + " ---");

        bool sht_ok = readSHT21();
        bool dht_ok = readDHT22();
        readMQ135();

        if (sht_ok) {
            shtFailCount = 0;
            shtEverOk = true;
        } else {
            if (shtFailCount < 255) shtFailCount++;
            Serial.println("[WARN] SHT21 read failed! (" + String(shtFailCount) + " in a row)");
        }
        if (!dht_ok) Serial.println("[WARN] DHT22 read failed (keeping last good value)");

        sensorFault = (!shtEverOk) || (shtFailCount >= SENSOR_FAIL_LIMIT);

        int risk;
        if (sht_ok) {
            computeFeatures();
            updateRollingBuffers();
            risk = predictRiskThreshold();
        } else if (sensorFault) {
            risk = RISK_CAUTION;                
        } else {
            risk = currentData.risk_level;      
        }
        currentData.risk_level = risk;
        currentData.timestamp = now;
        hasFirstSample = true;

        updateAlerts(risk);
        logToSD();
        logToSerial();

        String riskStr = sensorFault ? "SENSOR FAULT" :
                         (risk == 0) ? "SAFE" : (risk == 1) ? "CAUTION" : "DANGER";
        Serial.println("Risk: " + riskStr);
    }

    if (now - lastDisplayTime >= DISPLAY_REFRESH_MS) {
        lastDisplayTime = now;
        updateDisplay();
    }

    handleDashboard();
    delay(10);
}


void initSensors() {
    Serial.println("[INIT] Sensors...");

    // SHT21 (I2C 0x40)
    delay(100);                                  
    Serial.print("  SHT21: ");
    sht21.begin();                            
    if (i2cDevicePresent(0x40)) {
        Serial.println("OK (I2C 0x40)");
    } else {
        Serial.println("NOT FOUND - check SDA=21, SCL=22, VCC=3.3V");
    }


    dht.begin();
    delay(2000);
    float test_temp = dht.readTemperature();
    if (!isnan(test_temp)) {
        Serial.println("  DHT22: OK");
    } else {
        Serial.println("  DHT22: NOT READY (check DATA=GPIO4, VCC=3.3V)");
    }

    analogReadResolution(12);
    analogSetPinAttenuation(MQ135_PIN, ADC_11db);
    pinMode(MQ135_PIN, INPUT);
    Serial.println("  MQ-135: OK (GPIO34, Analog)");

    Serial.println("[INIT] Sensors complete.");
}

void initDisplay() {
    Serial.println("[INIT] TFT Display (ST7735)...");
    display.initR(ST7735_INIT_OPTION);
    display.setRotation(0);
    display.fillScreen(COLOR_BLACK);

    display.setTextWrap(false);
    display.setTextSize(2);
    display.setTextColor(COLOR_CYAN);
    display.setCursor(10, 10);
    display.print("Trach");
    display.setTextColor(COLOR_WHITE);
    display.print("Guard");

    display.setTextSize(1);
    display.setTextColor(COLOR_GRAY);
    display.setCursor(15, 35);
    display.print("Asthma Monitor");

    display.setTextColor(COLOR_GREEN);
    display.setCursor(10, 55);
    display.print("SHT21 + DHT22");
    display.setCursor(10, 65);
    display.print("Initializing...");

    display.setTextColor(COLOR_GRAY);
    display.setCursor(10, 140);
    display.print("TFT: ST7735 1.8\"");
    display.setCursor(10, 150);
    display.print("Edge-AI Ready");

    Serial.println("  TFT ST7735: OK (128x160, Color)");
    Serial.println("[INIT] Display complete.");
}

void initSD() {
    Serial.println("[INIT] SD Card...");
    sdAvailable = SD.begin(SD_CS_PIN, SPI, 4000000);
    if (!sdAvailable) {                       
        delay(300);
        sdAvailable = SD.begin(SD_CS_PIN, SPI, 4000000);
    }
    if (sdAvailable && SD.cardType() == CARD_NONE) sdAvailable = false;

    if (!sdAvailable) {
        Serial.println("  SD Card: FAILED! (FAT32 card? fully inserted? MISO=GPIO19? CS=GPIO5?)");
        return;
    }
    Serial.println("  SD Card: OK");
    if (!SD.exists("/trach_log.csv")) {
        logFile = SD.open("/trach_log.csv", FILE_WRITE);
        if (logFile) {
            logFile.println("sample,timestamp,sht21_temp,sht21_hum,dht22_temp,dht22_hum,mq135_raw,temp_delta,hum_delta,risk_level");
            logFile.close();
            Serial.println("  Log file created");
        }
    }
}

void initAlerts() {
    Serial.println("[INIT] Alert System...");
    pinMode(LED_GREEN, OUTPUT);
    pinMode(LED_YELLOW, OUTPUT);
    pinMode(LED_RED, OUTPUT);
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(LED_GREEN, LOW);
    digitalWrite(LED_YELLOW, LOW);
    digitalWrite(LED_RED, LOW);
    Serial.println("  LEDs: OK (25=G, 26=Y, 27=R)");
    Serial.println("  Buzzer: OK (GPIO14)");
    Serial.println("[INIT] Alerts complete.");
}

bool readSHT21() {

    if (!i2cDevicePresent(0x40)) {
        Serial.println("  [SHT21] not found on I2C (check wiring)");
        return false;
    }
    sht21.read();                              
    float temp = sht21.getTemperature();
    float hum = sht21.getHumidity();

    if (isnan(temp) || isnan(hum)) {
        Serial.println("  [SHT21] NaN reading");
        return false;
    }
    if (temp < -40 || temp > 80 || hum <= 0 || hum > 100) {
        Serial.println("  [SHT21] Out of range: T=" + String(temp) + " H=" + String(hum));
        return false;
    }

    currentData.sht21_temp = temp;
    currentData.sht21_hum = hum;

    Serial.print("  [SHT21] T=");
    Serial.print(temp, 2);
    Serial.print("C H=");
    Serial.print(hum, 2);
    Serial.println("%");

    return true;
}

bool readDHT22() {                    
    float temp = dht.readTemperature();
    float hum = dht.readHumidity();

    if (isnan(temp) || isnan(hum)) {
        Serial.println("  [DHT22] NaN reading");
        return false;
    }

    currentData.dht22_temp = temp; 
    currentData.dht22_hum = hum;
    dhtEverOk = true;

    Serial.print("  [DHT22] T=");
    Serial.print(temp, 2);
    Serial.print("C H=");
    Serial.print(hum, 2);
    Serial.println("%");

    return true;
}

void readMQ135() {
    long sum = 0;
    for (int i = 0; i < MQ135_SAMPLES; i++) {
        sum += analogRead(MQ135_PIN);
        delayMicroseconds(300);
    }
    int raw = (int)(sum / MQ135_SAMPLES);
    currentData.mq135_raw = raw;
    Serial.print("  [MQ135] Raw=");
    Serial.println(raw);
}


void computeFeatures() {
    currentData.temp_delta = dhtEverOk ? (currentData.dht22_temp - currentData.sht21_temp) : 0.0f;
    currentData.hum_delta = dhtEverOk ? (currentData.dht22_hum - currentData.sht21_hum) : 0.0f;

    features[0] = currentData.sht21_temp;     
    features[1] = currentData.sht21_hum;    
    features[2] = currentData.dht22_temp;    
    features[3] = currentData.dht22_hum;   
    features[4] = (float)currentData.mq135_raw;
    features[5] = currentData.temp_delta;
    features[6] = currentData.hum_delta;

    int hr = currentHour();                      
    float hf = (hr >= 0) ? (float)hr : 0.0f;
    features[7] = sin(2 * PI * hf / 24.0);
    features[8] = cos(2 * PI * hf / 24.0);

    float avg_temp = 0, avg_hum = 0, avg_mq = 0;
    int count = rolling_full ? ROLLING_WINDOW : rolling_idx;
    if (count > 0) {
        for (int i = 0; i < count; i++) {
            avg_temp += rolling_temp_buf[i];
            avg_hum += rolling_hum_buf[i];
            avg_mq += rolling_mq_buf[i];
        }
        avg_temp /= count;
        avg_hum /= count;
        avg_mq /= count;
    }
    features[9] = avg_temp;
    features[10] = avg_hum;
    features[11] = avg_mq;

    features[12] = prev_stoma_temp > 0 ? currentData.sht21_temp - prev_stoma_temp : 0;
    features[13] = prev_stoma_hum > 0 ? currentData.sht21_hum - prev_stoma_hum : 0;

    features[14] = (currentData.sht21_temp < TEMP_DANGER_LOW) ? 1.0f : 0.0f;
    features[15] = (currentData.sht21_hum < HUM_DANGER_LOW) ? 1.0f : 0.0f;
    features[16] = (currentData.mq135_raw > MQ_DANGER_HIGH) ? 1.0f : 0.0f;
    features[17] = features[14] + features[15] + features[16];
    features[18] = currentData.sht21_temp * currentData.sht21_hum;

    prev_stoma_temp = currentData.sht21_temp;
    prev_stoma_hum = currentData.sht21_hum;
}

void updateRollingBuffers() {
    rolling_temp_buf[rolling_idx] = currentData.sht21_temp;
    rolling_hum_buf[rolling_idx] = currentData.sht21_hum;
    rolling_mq_buf[rolling_idx] = (float)currentData.mq135_raw;

    rolling_idx++;
    if (rolling_idx >= ROLLING_WINDOW) {
        rolling_idx = 0;
        rolling_full = true;
    }
}


int predictRiskThreshold() {
    int cold_risk = (currentData.sht21_temp < TEMP_DANGER_LOW) ? 2 :
                    (currentData.sht21_temp < TEMP_CAUTION_LOW) ? 1 : 0;

    int dry_risk = (currentData.sht21_hum < HUM_DANGER_LOW) ? 2 :
                   (currentData.sht21_hum < HUM_CAUTION_LOW) ? 1 : 0;

    int pollution_risk = (currentData.mq135_raw > MQ_DANGER_HIGH) ? 2 :
                         (currentData.mq135_raw > MQ_CAUTION_HIGH) ? 1 : 0;

    int max_risk = max(cold_risk, max(dry_risk, pollution_risk));

    int hour = currentHour();
    if (hour >= 3 && hour <= 6 && max_risk > 0) {
        max_risk = min(max_risk + 1, 2);
    }

    return max_risk;
}

float normalize(float value, float min_val, float max_val) {
    if (max_val - min_val < 0.0001f) return 0.0f;
    float norm = (value - min_val) / (max_val - min_val);
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;
    return norm;
}


void updateAlerts(int risk) {
    digitalWrite(LED_GREEN, LOW);
    digitalWrite(LED_YELLOW, LOW);
    digitalWrite(LED_RED, LOW);

    switch (risk) {
        case RISK_SAFE:
            digitalWrite(LED_GREEN, HIGH);
            break;
        case RISK_CAUTION:
            digitalWrite(LED_YELLOW, HIGH);
            if (sampleCount % 6 == 0) buzzerPattern(RISK_CAUTION);
            break;
        case RISK_DANGER:
            digitalWrite(LED_RED, HIGH);
            buzzerPattern(RISK_DANGER);
            break;
    }
}

void buzzerPattern(int risk) {
    if (risk == RISK_CAUTION) {
        tone(BUZZER_PIN, 1000, 200);
    } else if (risk == RISK_DANGER) {
        for (int i = 0; i < 3; i++) {
            tone(BUZZER_PIN, 1500, 300);
            delay(400);
        }
    }
}

void updateDisplay() {
    if (!hasFirstSample) return;             
    if (sensorFault) { drawFaultScreen(); return; }
    switch (currentData.risk_level) {
        case RISK_SAFE: drawSafeScreen(); break;
        case RISK_CAUTION: drawCautionScreen(); break;
        case RISK_DANGER: drawDangerScreen(); break;
    }
}

void drawFaultScreen() {
    display.fillScreen(COLOR_BLACK);
    display.fillRect(0, 0, TFT_WIDTH, 25, COLOR_ORANGE);
    display.setTextSize(2);
    display.setTextColor(COLOR_BLACK);
    display.setCursor(5, 5);
    display.print("SENSOR ERR");

    display.setTextSize(1);
    display.setTextColor(COLOR_YELLOW);
    display.setCursor(5, 40);
    display.print("SHT21 not responding");
    display.setTextColor(COLOR_WHITE);
    display.setCursor(5, 58);
    display.print("Check wiring:");
    display.setCursor(5, 72);
    display.print("SDA -> GPIO21");
    display.setCursor(5, 84);
    display.print("SCL -> GPIO22");
    display.setCursor(5, 96);
    display.print("VCC -> 3.3V, GND");
    display.setTextColor(COLOR_GRAY);
    display.setCursor(5, 145);
    display.print("Samples: ");
    display.print(sampleCount);
}

bool i2cDevicePresent(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

int currentHour() {
    if (!timeSynced) return -1;
    unsigned long elapsed = (millis() - clockBaseMillis) / 1000UL;
    return (int)(((clockBaseSec + elapsed) / 3600UL) % 24UL);
}

void drawSafeScreen() {
    display.fillScreen(COLOR_BLACK);
    display.fillRect(0, 0, TFT_WIDTH, 25, COLOR_DARKGREEN);
    display.setTextSize(2);
    display.setTextColor(COLOR_WHITE);
    display.setCursor(15, 5);
    display.print("SAFE");
    display.fillCircle(105, 12, 8, COLOR_GREEN);

    display.setTextSize(1);
    display.setTextColor(COLOR_CYAN);
    display.setCursor(5, 35);
    display.print("Stoma (SHT21):");
    display.setTextColor(COLOR_WHITE);
    display.setCursor(5, 48);
    display.print(currentData.sht21_temp, 1);
    display.print(" C  ");
    display.print(currentData.sht21_hum, 1);
    display.print(" %");

    display.setTextColor(COLOR_YELLOW);
    display.setCursor(5, 65);
    display.print("Room (DHT22):");
    display.setTextColor(COLOR_WHITE);
    display.setCursor(5, 78);
    display.print(currentData.dht22_temp, 1);
    display.print(" C  ");
    display.print(currentData.dht22_hum, 1);
    display.print(" %");

    display.setTextColor(COLOR_MAGENTA);
    display.setCursor(5, 95);
    display.print("Air Q (MQ135):");
    display.setTextColor(COLOR_WHITE);
    display.setCursor(5, 108);
    display.print(currentData.mq135_raw);
    display.print(" (Good)");

    display.setTextColor(COLOR_GRAY);
    display.setCursor(5, 125);
    display.print("dT:");
    display.print(currentData.temp_delta, 1);
    display.print(" dH:");
    display.print(currentData.hum_delta, 1);

    display.setCursor(5, 145);
    display.print("Samples: ");
    display.print(sampleCount);
}

void drawCautionScreen() {
    display.fillScreen(COLOR_BLACK);
    display.fillRect(0, 0, TFT_WIDTH, 25, COLOR_ORANGE);
    display.setTextSize(2);
    display.setTextColor(COLOR_BLACK);
    display.setCursor(5, 5);
    display.print("CAUTION");
    display.fillCircle(105, 12, 8, COLOR_YELLOW);

    display.setTextSize(1);
    display.setTextColor(COLOR_YELLOW);
    display.setCursor(5, 30);
    display.print("Check environment!");

    display.setTextColor(COLOR_WHITE);
    display.setCursor(5, 48);
    display.print("SHT21: ");
    display.print(currentData.sht21_temp, 1);
    display.print("C ");
    display.print(currentData.sht21_hum, 1);
    display.print("%");

    display.setCursor(5, 62);
    display.print("DHT22: ");
    display.print(currentData.dht22_temp, 1);
    display.print("C ");
    display.print(currentData.dht22_hum, 1);
    display.print("%");

    display.setCursor(5, 76);
    display.print("MQ135: ");
    display.print(currentData.mq135_raw);

    display.setTextColor(COLOR_ORANGE);
    display.setCursor(5, 95);
    display.print("Risk Factors:");
    display.setTextColor(COLOR_WHITE);

    int y = 108;
    if (currentData.sht21_temp < TEMP_CAUTION_LOW) {
        display.setCursor(5, y); display.print("- Cold air!"); y += 12;
    }
    if (currentData.sht21_hum < HUM_CAUTION_LOW) {
        display.setCursor(5, y); display.print("- Dry air!"); y += 12;
    }
    if (currentData.mq135_raw > MQ_CAUTION_HIGH) {
        display.setCursor(5, y); display.print("- Poor air!"); y += 12;
    }

    display.setTextColor(COLOR_CYAN);
    display.setCursor(5, 145);
    display.print("Action: Use humidifier");
}

void drawDangerScreen() {
    static bool flash = false;
    flash = !flash;
    if (flash) display.fillScreen(COLOR_DARKRED);
    else display.fillScreen(COLOR_BLACK);

    display.fillRect(0, 0, TFT_WIDTH, 30, COLOR_RED);
    display.setTextSize(2);
    display.setTextColor(COLOR_WHITE);
    display.setCursor(10, 7);
    display.print("DANGER!");
    display.fillCircle(105, 15, 10, COLOR_WHITE);
    display.fillCircle(105, 15, 7, COLOR_RED);

    display.setTextSize(1);
    display.setTextColor(COLOR_RED);
    display.setCursor(5, 38);
    display.print("IMMEDIATE ACTION!");

    display.setTextSize(2);
    display.setTextColor(COLOR_WHITE);
    display.setCursor(5, 55);
    display.print(currentData.sht21_temp, 1);
    display.print("C");
    display.setTextSize(1);
    display.setCursor(80, 58);
    display.print(currentData.sht21_hum, 1);
    display.print("%");

    display.setTextColor(COLOR_YELLOW);
    display.setCursor(5, 80);
    display.print("CRITICAL:");
    display.setTextColor(COLOR_WHITE);

    int y = 93;
    if (currentData.sht21_temp < TEMP_DANGER_LOW) {
        display.setCursor(5, y); display.print("- MUCUS: Cold!"); y += 13;
    }
    if (currentData.sht21_hum < HUM_DANGER_LOW) {
        display.setCursor(5, y); display.print("- MUCUS: Dry!"); y += 13;
    }
    if (currentData.mq135_raw > MQ_DANGER_HIGH) {
        display.setCursor(5, y); display.print("- ASTHMA TRIGGER!"); y += 13;
    }

    display.setTextColor(COLOR_CYAN);
    display.setCursor(5, 140);
    display.print("Close window!");
    display.setCursor(5, 152);
    display.print("Use inhaler!");
}

void logToSD() {
    if (!sdAvailable) return;
    logFile = SD.open("/trach_log.csv", FILE_APPEND);
    if (logFile) {
        logFile.print(sampleCount);
        logFile.print(",");
        logFile.print(millis());
        logFile.print(",");
        logFile.print(currentData.sht21_temp, 2);
        logFile.print(",");
        logFile.print(currentData.sht21_hum, 2);
        logFile.print(",");
        logFile.print(currentData.dht22_temp, 2);
        logFile.print(",");
        logFile.print(currentData.dht22_hum, 2);
        logFile.print(",");
        logFile.print(currentData.mq135_raw);
        logFile.print(",");
        logFile.print(currentData.temp_delta, 2);
        logFile.print(",");
        logFile.print(currentData.hum_delta, 2);
        logFile.print(",");
        logFile.println(currentData.risk_level);
        logFile.close();
    }
}

void logToSerial() {
    Serial.print(sampleCount);
    Serial.print(",");
    Serial.print(millis());
    Serial.print(",");
    Serial.print(currentData.sht21_temp, 2);
    Serial.print(",");
    Serial.print(currentData.sht21_hum, 2);
    Serial.print(",");
    Serial.print(currentData.dht22_temp, 2);
    Serial.print(",");
    Serial.print(currentData.dht22_hum, 2);
    Serial.print(",");
    Serial.print(currentData.mq135_raw);
    Serial.print(",");
    Serial.print(currentData.temp_delta, 2);
    Serial.print(",");
    Serial.print(currentData.hum_delta, 2);
    Serial.print(",");
    Serial.println(currentData.risk_level);
}

void loadScalerParams() {
    feature_min[0] = 15.0f; feature_max[0] = 40.0f;
    feature_min[1] = 20.0f; feature_max[1] = 90.0f;
    feature_min[2] = 15.0f; feature_max[2] = 40.0f;
    feature_min[3] = 20.0f; feature_max[3] = 90.0f;
    feature_min[4] = 0.0f;  feature_max[4] = 1024.0f;
    feature_min[5] = -5.0f; feature_max[5] = 5.0f;
    feature_min[6] = -10.0f; feature_max[6] = 10.0f;
    feature_min[7] = -1.0f; feature_max[7] = 1.0f;
    feature_min[8] = -1.0f; feature_max[8] = 1.0f;
    feature_min[9] = 15.0f; feature_max[9] = 40.0f;
    feature_min[10] = 20.0f; feature_max[10] = 90.0f;
    feature_min[11] = 0.0f; feature_max[11] = 1024.0f;
    feature_min[12] = -2.0f; feature_max[12] = 2.0f;
    feature_min[13] = -5.0f; feature_max[13] = 5.0f;
    feature_min[14] = 0.0f; feature_max[14] = 1.0f;
    feature_min[15] = 0.0f; feature_max[15] = 1.0f;
    feature_min[16] = 0.0f; feature_max[16] = 1.0f;
    feature_min[17] = 0.0f; feature_max[17] = 3.0f;
    feature_min[18] = 300.0f; feature_max[18] = 3600.0f;

    Serial.println("[INIT] Scaler params loaded (placeholder values)");
    Serial.println("  NOTE: Update after ML training!");
}

WebServer server(80);

const char DASHBOARD_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta charset="UTF-8">
<title>TrachBreeze Dashboard</title>
<style>
  body { font-family: Arial; background:#0d1117; color:#e6edf3; text-align:center; margin:0; padding:15px; }
  h1 { color:#58a6ff; margin:5px 0 15px; }
  .card { background:#161b22; border-radius:12px; padding:15px; margin:10px auto; max-width:420px; border:2px solid #30363d; }
  .big { font-size:34px; font-weight:bold; }
  .label { color:#8b949e; font-size:13px; }
  .row { display:flex; justify-content:space-around; margin-top:8px; }
  .risk-safe { border-color:#3fb950; } .risk-safe .big { color:#3fb950; }
  .risk-caution { border-color:#f0b429; } .risk-caution .big { color:#f0b429; }
  .risk-danger { border-color:#f85149; animation:blink 1s infinite; } .risk-danger .big { color:#f85149; }
  @keyframes blink { 50% { background:#3d0d0d; } }
  .val { font-size:22px; font-weight:bold; }
  .sub { font-size:12px; color:#8b949e; }
</style>
</head>
<body>
<h1>TrachBreeze Live Dashboard</h1>
<div id="riskCard" class="card">
  <div class="label">RISK STATUS</div>
  <div class="big" id="risk">--</div>
</div>
<div class="card">
  <div class="label">STOMA (SHT21)</div>
  <div class="row">
    <div><div class="val" id="st">--</div><div class="sub">Temp (C)</div></div>
    <div><div class="val" id="sh">--</div><div class="sub">Hum (%)</div></div>
  </div>
</div>
<div class="card">
  <div class="label">ROOM (DHT22)</div>
  <div class="row">
    <div><div class="val" id="rt">--</div><div class="sub">Temp (C)</div></div>
    <div><div class="val" id="rh">--</div><div class="sub">Hum (%)</div></div>
  </div>
</div>
<div class="card">
  <div class="label">AIR QUALITY (MQ-135)</div>
  <div class="big" id="mq">--</div>
  <div class="sub" id="samples">Samples: 0</div>
</div>
<script>
function refresh() {
  fetch('/data').then(r => r.json()).then(d => {
    document.getElementById('risk').textContent = d.risk;
    var card = document.getElementById('riskCard');
    card.className = 'card ' + (d.risk === 'SAFE' ? 'risk-safe' : d.risk === 'DANGER' ? 'risk-danger' : 'risk-caution');
    document.getElementById('st').textContent = d.st;
    document.getElementById('sh').textContent = d.sh;
    document.getElementById('rt').textContent = d.rt;
    document.getElementById('rh').textContent = d.rh;
    document.getElementById('mq').textContent = d.mq;
    document.getElementById('samples').textContent = 'Samples: ' + d.n;
  }).catch(()=>{});
}
setInterval(refresh, 2000);
refresh();
// tell the ESP32 the real time (used only for the night-time rule)
var t0 = new Date();
fetch('/sync?h=' + t0.getHours() + '&m=' + t0.getMinutes()).catch(function(){});
</script>
</body>
</html>
)rawliteral";

void setupDashboard() {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("TrachBreeze", "breeze12345", 1, 0, 2);   
    WiFi.setTxPower(WIFI_POWER_8_5dBm);                    
    Serial.println("[DASH] WiFi AP started: TrachBreeze / breeze12345");
    Serial.print("[DASH] Open browser: http://");
    Serial.println(WiFi.softAPIP());

    server.on("/", []() { server.send_P(200, "text/html", DASHBOARD_PAGE); });

    server.on("/data", []() {
        String risk;
        if (sensorFault)                                  risk = "SENSOR FAULT";
        else if (currentData.risk_level == RISK_SAFE)     risk = "SAFE";
        else if (currentData.risk_level == RISK_CAUTION)  risk = "CAUTION";
        else                                              risk = "DANGER";
        String json = "{\"risk\":\"" + risk + "\",\"st\":" + String(currentData.sht21_temp, 1)
                    + ",\"sh\":" + String(currentData.sht21_hum, 1)
                    + ",\"rt\":" + String(currentData.dht22_temp, 1)
                    + ",\"rh\":" + String(currentData.dht22_hum, 1)
                    + ",\"mq\":" + String(currentData.mq135_raw)
                    + ",\"n\":" + String(sampleCount) + "}";
        server.send(200, "application/json", json);
    });

    server.on("/sync", []() {
        if (server.hasArg("h") && server.hasArg("m")) {
            int h = server.arg("h").toInt();
            int m = server.arg("m").toInt();
            if (h >= 0 && h < 24 && m >= 0 && m < 60) {
                clockBaseSec = (unsigned long)h * 3600UL + (unsigned long)m * 60UL;
                clockBaseMillis = millis();
                timeSynced = true;
            }
        }
        server.send(200, "text/plain", "ok");
    });

    server.begin();
    Serial.println("[DASH] Web server running!");
}

void handleDashboard() {
    server.handleClient();
}
