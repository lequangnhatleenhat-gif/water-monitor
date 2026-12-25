#define BLYNK_TEMPLATE_ID "TMPL6f8wPUroy"
#define BLYNK_TEMPLATE_NAME "HETHONGGIAMSATLULUT"
#include "secrets.h"
#include <ArduinoJson.h>
#include <time.h>
#include <Preferences.h>
#include "AlertReminderPolicy.h"

#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <math.h>
#include <esp_system.h>
#include <esp_task_wdt.h>

// ================= WIFI =================
#define USE_ORIGINAL_WIFI 1
#if USE_ORIGINAL_WIFI
const char* ssid = ORIGINAL_WIFI_SSID;
const char* pass = ORIGINAL_WIFI_PASSWORD;
#else
const char* ssid = TEST_WIFI_SSID;
const char* pass = TEST_WIFI_PASSWORD;
#endif

// ================= CHAN KET NOI =================
#define SDA_PIN     23
#define SCL_PIN     22
#define TRIG_PIN    18
#define ECHO_PIN    19
#define LED_GREEN   26
#define LED_RED     25
#define BUZZER_PIN  27
#define PUMP_RELAY_PIN 33  // Relay may bom, kich HIGH
#define MPU_ADDR    0x68
#define LCD_ADDR    0x27

// ================= WEBSITE RENDER =================
const char* WEB_STATUS_URL = "https://water-monitor-cgci.onrender.com/api/status";

LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);
BlynkTimer timer;

// ================= CAU HINH =================
float ANGLE_LIMIT = 5.0;
float WATER_ALARM_PERCENT = 70.0;
const unsigned long PUMP_DELAY_TIME = 5000; // Muc nuoc vuot nguong lien tuc bao lau thi bat bom (ms)

const unsigned long CALIB_TIME = 2000;
const unsigned long SENSOR_INTERVAL = 100;
const unsigned long LCD_INTERVAL = 300;

// ================= CHONG NHIEU =================
float PUMP_OFF_PERCENT = 65.0;               // Hysteresis: tat bom khi nuoc < 65%
const unsigned long PUMP_MIN_SWITCH = 5000;        // Toi thieu giua 2 lan dong/cat relay (ms)
const unsigned long NOISE_BLANK_TIME = 300;        // Bo qua cam bien sau khi relay dong/cat (ms)
const int SENSOR_FAIL_LIMIT = 3;                   // So lan doc hong lien tiep moi bao loi
const int LANDSLIDE_CONFIRM = 5;                   // So mau lien tiep vuot goc moi bao sat lo
const unsigned long LCD_HEALTH_INTERVAL = 2000;    // Kiem tra LCD con song moi 2 giay
const unsigned long LCD_REFRESH_INTERVAL = 30000;  // Khoi tao lai LCD dinh ky de xoa rac
const uint32_t WDT_TIMEOUT_S = 15;                 // Watchdog 15 giay

unsigned long noiseBlankUntil = 0;
unsigned long lastPumpSwitch = 0;
unsigned long lastLcdHealth = 0;
unsigned long lastLcdRefresh = 0;

int mpuFailCount = 0;
int distFailCount = 0;
int landslideCount = 0;

// ================= MPU6050 =================
float offsetX = 0;
float offsetY = 0;
float sumX = 0;
float sumY = 0;
int mpuSamples = 0;

// ================= HC-SR04 =================
float distanceBaseline = 0;
float distanceSum = 0;
int distanceSamples = 0;

float distanceNow = -1;
float waterPercent = 0;
int waterDisplayPercent = 0;

// ================= TRANG THAI =================
bool calibrated = false;
bool mpuError = false;
bool distanceError = false;

bool mpuOK = false;
bool distanceOK = false;

bool landslide = false;
bool highWater = false;

float deviationX = 0;
float deviationY = 0;

int lastReportedLevel = 0;

// ================= MAY BOM =================
bool pumpRunning = false;
bool pumpDelayTiming = false;
unsigned long pumpWarningStartTime = 0;

// Trang thai da gui Event gan nhat
// 0 = An toan
// 1 = Lu lut
// 2 = Sat lo
// 3 = Lu lut va sat lo
// 4 = Loi cam bien
int lastAlertState = 0;
AlertReminderPolicy blynkReminder;
Preferences notificationPrefs;
struct NotificationBudget { uint32_t day = 0; uint32_t count = 0; } notificationBudget;
bool notificationPrefsReady = false;

// Trang thai gui len website
String lastWebStatus = "";
unsigned long lastWebSendTime = 0;
unsigned long lastWebFail = 0;             // Thoi diem gui that bai gan nhat
float lastWebLevel = -100;                 // Muc nuoc (%) da gui gan nhat
const float WEB_LEVEL_STEP = 2.0;          // Muc nuoc doi tu 2% tro len -> gui ngay
const unsigned long WEB_SEND_INTERVAL = 5000; // Heartbeat 5 giay de website biet ESP32 con song

// ================= WIFI TU KET NOI LAI =================
const unsigned long WIFI_RETRY_INTERVAL = 10000; // Mat WiFi: thu lai moi 10 giay
bool wifiWasConnected = false;
unsigned long lastWifiTry = 0;

// Goi lien tuc trong loop(), KHONG chan chuong trinh.
void maintainWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!wifiWasConnected) {
      wifiWasConnected = true;
      Serial.print("WIFI DA KET NOI, IP: ");
      Serial.println(WiFi.localIP());
    }
    return;
  }

  if (wifiWasConnected) {
    wifiWasConnected = false;
    Serial.println("MAT WIFI!");
  }

  if (millis() - lastWifiTry < WIFI_RETRY_INTERVAL) {
    return;
  }

  lastWifiTry = millis();
  Serial.print("Dang thu ket noi lai WiFi: ");
  Serial.println(ssid);

  WiFi.disconnect();
  WiFi.begin(ssid, pass);
}

// ================= THOI GIAN =================
unsigned long startTime = 0;
unsigned long lastSensorTime = 0;
unsigned long lastLcdTime = 0;
unsigned long lastSerialTime = 0;


// =================================================
// WATCHDOG (tu khoi dong lai neu ESP32 bi treo do nhieu)
// =================================================
void setupWatchdog() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t cfg;
  cfg.timeout_ms = WDT_TIMEOUT_S * 1000;
  cfg.idle_core_mask = 0;
  cfg.trigger_panic = true;
  esp_task_wdt_reconfigure(&cfg);
#else
  esp_task_wdt_init(WDT_TIMEOUT_S, true);
#endif
  esp_task_wdt_add(NULL); // theo doi task loop()
}

void printResetReason() {
  esp_reset_reason_t r = esp_reset_reason();
  Serial.print("Ly do reset: ");
  switch (r) {
    case ESP_RST_POWERON:  Serial.println("POWER ON"); break;
    case ESP_RST_SW:       Serial.println("SOFTWARE"); break;
    case ESP_RST_PANIC:    Serial.println("PANIC/LOI CHUONG TRINH"); break;
    case ESP_RST_INT_WDT:  Serial.println("INTERRUPT WATCHDOG"); break;
    case ESP_RST_TASK_WDT: Serial.println("TASK WATCHDOG (bi treo)"); break;
    case ESP_RST_BROWNOUT: Serial.println("BROWNOUT (SUT AP - kiem tra nguon!)"); break;
    default:               Serial.println((int)r); break;
  }
}


// =================================================
// MPU6050
// =================================================
bool wakeMPU() {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x6B);
  Wire.write(0x00);
  return Wire.endTransmission() == 0;
}

bool readMPU(byte reg, byte count, byte *data) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);

  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  if (Wire.requestFrom((uint8_t)MPU_ADDR, count) != count) {
    return false;
  }

  for (byte i = 0; i < count; i++) {
    data[i] = Wire.read();
  }

  return true;
}


// =================================================
// TINH GOC NGHIENG
// =================================================
bool readAngles(float &angleX, float &angleY) {
  byte data[6];

  if (!readMPU(0x3B, 6, data)) {
    return false;
  }

  int16_t axRaw = (int16_t)((data[0] << 8) | data[1]);
  int16_t ayRaw = (int16_t)((data[2] << 8) | data[3]);
  int16_t azRaw = (int16_t)((data[4] << 8) | data[5]);

  float ax = axRaw / 16384.0;
  float ay = ayRaw / 16384.0;
  float az = azRaw / 16384.0;

  angleX = atan2(ay, az) * 180.0 / PI;
  angleY = atan2(
    -ax,
    sqrt(ay * ay + az * az)
  ) * 180.0 / PI;

  return true;
}


// =================================================
// DOC HC-SR04
// =================================================
float readDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);

  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);

  digitalWrite(TRIG_PIN, LOW);

  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 30000);

  if (duration == 0) {
    return -1;
  }

  float distance = duration * 0.0343 / 2.0;

  if (distance < 2.0 || distance > 400.0) {
    return -1;
  }

  return distance;
}

// Doc 5 lan, lay trung vi -> loai bo gia tri nhieu dot bien
float readDistanceFiltered() {
  float v[5];
  int n = 0;

  for (int i = 0; i < 5; i++) {
    float d = readDistance();
    if (d > 0) {
      v[n++] = d;
    }
    delay(10);
  }

  if (n < 3) {
    return -1;
  }

  for (int i = 0; i < n - 1; i++) {
    for (int j = i + 1; j < n; j++) {
      if (v[j] < v[i]) {
        float t = v[i];
        v[i] = v[j];
        v[j] = t;
      }
    }
  }

  return v[n / 2];
}


// =================================================
// CAP NHAT LCD
// =================================================
void updateLCD() {
  lcd.setCursor(0, 0);

  if (!calibrated) {
    lcd.print("DANG CALIB...   ");
    lcd.setCursor(0, 1);
    lcd.print("GIU YEN CAM BIEN");
    return;
  }

  if (distanceError || !mpuOK) {
    lcd.print("LOI CAM BIEN    ");
    lcd.setCursor(0, 1);
    lcd.print("KIEM TRA SENSOR ");
    return;
  }

  lcd.print("MUC NUOC: ");

  if (waterDisplayPercent < 100) {
    lcd.print(" ");
  }

  if (waterDisplayPercent < 10) {
    lcd.print(" ");
  }

  lcd.print(waterDisplayPercent);
  lcd.print("%   ");

  lcd.setCursor(0, 1);

  if (landslide && highWater) {
    lcd.print("LUT CAO + SAT LO");
  } else if (landslide) {
    lcd.print("CANH BAO SAT LO ");
  } else if (highWater) {
    lcd.print("CANH BAO LUT CAO");
  } else {
    lcd.print("TRANG THAI: OK  ");
  }
}


// =================================================
// CHONG NHIEU I2C / LCD
// =================================================

// Giai phong bus I2C neu mot slave bi ket (giu SDA o muc thap)
void i2cBusClear() {
  Wire.end();

  pinMode(SDA_PIN, INPUT_PULLUP);
  pinMode(SCL_PIN, OUTPUT);

  // 9 xung clock de slave nha SDA
  for (int i = 0; i < 9; i++) {
    digitalWrite(SCL_PIN, HIGH);
    delayMicroseconds(5);
    digitalWrite(SCL_PIN, LOW);
    delayMicroseconds(5);
  }

  // Tao dieu kien STOP
  pinMode(SDA_PIN, OUTPUT);
  digitalWrite(SDA_PIN, LOW);
  delayMicroseconds(5);
  digitalWrite(SCL_PIN, HIGH);
  delayMicroseconds(5);
  digitalWrite(SDA_PIN, HIGH);
  delayMicroseconds(5);
}

void i2cStart() {
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000);  // 100 kHz: it nhay nhieu hon 400 kHz
  Wire.setTimeOut(50);    // Khong bao gio treo vo han tren bus
}

bool i2cAlive(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

// Khoi phuc toan bo: bus I2C + LCD + danh thuc lai MPU6050
void recoverI2C() {
  i2cBusClear();
  i2cStart();

  lcd.init();
  lcd.backlight();
  lcd.clear();

  wakeMPU(); // MPU co the bi reset do sut ap -> tro lai che do ngu

  lastLcdRefresh = millis();
  updateLCD();
}

void checkLcdHealth() {
  unsigned long now = millis();

  // 1) Kiem tra LCD con phan hoi khong
  if (now - lastLcdHealth >= LCD_HEALTH_INTERVAL) {
    lastLcdHealth = now;

    if (!i2cAlive(LCD_ADDR)) {
      Serial.println("LCD MAT PHAN HOI -> KHOI PHUC I2C");
      recoverI2C();
      return;
    }
  }

  // 2) Khoi tao lai dinh ky de xoa ky tu rac / cau hinh bi sai do nhieu
  if (now - lastLcdRefresh >= LCD_REFRESH_INTERVAL) {
    lastLcdRefresh = now;
    lcd.init();
    lcd.backlight();
    updateLCD();
  }
}


// =================================================
// GUI DU LIEU BLYNK V0, V1, V2
// =================================================
void sendBlynkData() {
  if (!Blynk.connected()) {
    return;
  }

  if (!calibrated) {
    Blynk.virtualWrite(V1, "DANG CALIB");
    Blynk.virtualWrite(V2, "DANG CALIB");
    return;
  }

  if (distanceError || !mpuOK) {
    Blynk.virtualWrite(V1, "LOI CAM BIEN");
    Blynk.virtualWrite(V2, "LOI CAM BIEN");
    return;
  }

  // V0: muc nuoc theo bac 10%
  Blynk.virtualWrite(V0, waterDisplayPercent);

  // V1: trang thai sat lo
  if (landslide) {
    Blynk.virtualWrite(V1, "SAT LO");
  } else {
    Blynk.virtualWrite(V1, "AN TOAN");
  }

  // V2: trang thai tong hop
  if (highWater && landslide) {
    Blynk.virtualWrite(V2, "CO LU LUT VA SAT LO");
  } else if (highWater) {
    Blynk.virtualWrite(V2, "CO LU LUT");
  } else if (landslide) {
    Blynk.virtualWrite(V2, "CO SAT LO");
  } else {
    Blynk.virtualWrite(V2, "AN TOAN");
  }
}


// =================================================
// GUI EVENT VA THONG BAO DIEN THOAI
// =================================================
void checkAndSendEvent() {
  if (!calibrated) {
    return;
  }

  int currentState;

  if (distanceError || !mpuOK) {
    currentState = 4;
  } else if (highWater && landslide) {
    currentState = 3;
  } else if (highWater) {
    currentState = 1;
  } else if (landslide) {
    currentState = 2;
  } else {
    currentState = 0;
  }

  const unsigned long now = millis();
  if (currentState == 0 || currentState == 4) {
    blynkReminder.due(currentState, Blynk.connected(), now);
    lastAlertState = currentState;
    return;
  }
  if (!blynkReminder.due(currentState, Blynk.connected(), now)) return;
  const time_t utc = time(nullptr);
  if (utc < 1700000000) return;
  if (!notificationPrefsReady) {
    notificationPrefsReady = notificationPrefs.begin("wm-notify", false);
    if (!notificationPrefsReady) return;
    if (notificationPrefs.getBytesLength("budget") == sizeof(notificationBudget)) {
      notificationPrefs.getBytes("budget", &notificationBudget, sizeof(notificationBudget));
    }
  }
  const uint32_t day = (uint32_t)(utc / 86400);
  if (notificationBudget.day != day) { notificationBudget.day = day; notificationBudget.count = 0; }
  if (notificationBudget.count >= 90) return;
  ++notificationBudget.count;
  if (notificationPrefs.putBytes("budget", &notificationBudget, sizeof(notificationBudget)) != sizeof(notificationBudget)) return;

  if (currentState == 1) {
    Blynk.logEvent(
      "canhbaolulut",
      String("CANH BAO: Muc nuoc vuot ") + String(WATER_ALARM_PERCENT, 0) + "%!"
    );

    Serial.println("Da gui Event: LU LUT");

  } else if (currentState == 2) {
    Blynk.logEvent(
      "canhsatlo",
      "CANH BAO: Phat hien nguy co sat lo!"
    );

    Serial.println("Da gui Event: SAT LO");

  } else if (currentState == 3) {
    Blynk.logEvent(
      "lulu_satlo",
      "NGUY HIEM: Co ca lu lut va nguy co sat lo!"
    );

    Serial.println("Da gui Event: LU LUT + SAT LO");

  } else if (currentState == 4) {
    // Loi cam bien: khong gui Event sat lo hay lu lut sai
    Serial.println("CANH BAO: LOI CAM BIEN");

  } else if (currentState == 0) {
    Serial.println("Trang thai tro lai an toan");
  }

  blynkReminder.sent(now);
  Serial.printf("BLYNK REMINDER %u/3 | budget=%lu/90\n", blynkReminder.sentCount, (unsigned long)notificationBudget.count);
  lastAlertState = currentState;
}


// Tu ket noi lai Blynk ma khong chan luong gui website
void reconnectBlynk() {
  if (WiFi.status() == WL_CONNECTED && !Blynk.connected()) {
    Serial.println("Dang thu ket noi lai Blynk...");
    Blynk.connect(1000);
  }
}

// =================================================
// GUI TRANG THAI LEN WEBSITE RENDER
// API: POST /api/status
// Body: status + waterLevel + waterSensorOk + tiltSensorOk
// =================================================
// Shared snapshots avoid reading mutable sensor state from the network task.
struct TelemetrySnapshot {
  bool calibrated = false;
  bool waterOk = false;
  bool tiltOk = false;
  bool flood = false;
  bool slide = false;
  bool pump = false;
  bool buzzerEnabled = true;
  float water = 0;
  float x = 0;
  float y = 0;
  int64_t applied = -1;
};
struct RemoteSettings {
  bool valid = false;
  bool buzzerEnabled = true;
  int mode = 0;
  float water = 70;
  float tilt = 5;
  int64_t revision = -1;
  unsigned long received = 0;
  unsigned long lease = 0;
};
portMUX_TYPE exchangeMux = portMUX_INITIALIZER_UNLOCKED;
TelemetrySnapshot telemetry;
RemoteSettings remoteSettings;
int remotePumpMode = 0;
bool buzzerEnabled = true;
int64_t appliedControlRevision = -1;

void applyRemoteSettings() {
  RemoteSettings config;
  portENTER_CRITICAL(&exchangeMux);
  config = remoteSettings;
  portEXIT_CRITICAL(&exchangeMux);
  if (!config.valid) return;
  buzzerEnabled = config.buzzerEnabled;
  WATER_ALARM_PERCENT = config.water;
  PUMP_OFF_PERCENT = config.water - 5.0f;
  ANGLE_LIMIT = config.tilt;
  bool fresh = millis() - config.received < config.lease;
  remotePumpMode = config.mode == 0 || fresh ? config.mode : 0;
  appliedControlRevision = config.mode == 0 || fresh ? config.revision : -1;
}

void publishTelemetry() {
  TelemetrySnapshot sample;
  sample.calibrated = calibrated;
  sample.waterOk = calibrated && distanceOK && !distanceError;
  sample.tiltOk = calibrated && mpuOK && !mpuError;
  sample.flood = sample.waterOk && highWater;
  sample.slide = sample.tiltOk && landslide;
  sample.pump = pumpRunning;
  sample.buzzerEnabled = buzzerEnabled;
  sample.water = sample.waterOk ? constrain(waterPercent, 0.0f, 100.0f) : 0;
  sample.x = sample.tiltOk ? deviationX : 0;
  sample.y = sample.tiltOk ? deviationY : 0;
  sample.applied = appliedControlRevision;
  portENTER_CRITICAL(&exchangeMux);
  telemetry = sample;
  portEXIT_CRITICAL(&exchangeMux);
}

void sendWebStatus() {
  if (WiFi.status() != WL_CONNECTED) return;
  // TLS certificate validation needs a valid clock. Never downgrade to insecure TLS.
  if (time(nullptr) < 1700000000) {
    Serial.println("WEB: dang cho dong bo gio NTP de xac thuc HTTPS");
    return;
  }
  TelemetrySnapshot sample;
  portENTER_CRITICAL(&exchangeMux);
  sample = telemetry;
  portEXIT_CRITICAL(&exchangeMux);
  const char* status = sample.flood ? (sample.slide ? "BOTH" : "FLOOD") : (sample.slide ? "LANDSLIDE" : "SAFE");
  JsonDocument body;
  body["status"] = status;
  body["waterLevel"] = sample.water;
  body["waterSensorOk"] = sample.waterOk;
  body["tiltSensorOk"] = sample.tiltOk;
  body["pumpRunning"] = sample.pump;
  body["buzzerEnabled"] = sample.buzzerEnabled;
  body["tiltX"] = sample.x;
  body["tiltY"] = sample.y;
  body["appliedRevision"] = sample.applied;
  String payload;
  serializeJson(body, payload);
  static NetworkClientSecure client;
  static HTTPClient http;
  static bool initialized = false;
  if (!initialized) {
    client.useBuiltinCACertBundle();
    client.setHandshakeTimeout(12);
    http.setReuse(true);
    initialized = true;
  }
  http.setConnectTimeout(5000);
  http.setTimeout(12000);
  if (!http.begin(client, WEB_STATUS_URL)) return;
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Key", WATER_DEVICE_KEY);
  int code = http.POST(payload);
  Serial.printf("WEB POST %s -> HTTP %d | pump=%s | ack=%lld\n", status, code, sample.pump ? "ON" : "OFF", (long long)sample.applied);
  if (code == 200) {
    JsonDocument response;
    DeserializationError error = deserializeJson(response, http.getString());
    const char* mode = response["pumpMode"] | "INVALID";
    float water = response["waterThreshold"] | -1.0f;
    float tilt = response["tiltThreshold"] | -1.0f;
    int64_t revision = response["revision"] | (int64_t)-1;
    if (!error && (strcmp(mode,"AUTO")==0 || strcmp(mode,"ON")==0 || strcmp(mode,"OFF")==0)
        && isfinite(water) && water>=10 && water<=95 && isfinite(tilt) && tilt>=1 && tilt<=45 && revision>=0) {
      RemoteSettings config;
      config.valid = true;
      config.buzzerEnabled = response["buzzerEnabled"] | true;
      config.mode = strcmp(mode,"ON")==0 ? 1 : strcmp(mode,"OFF")==0 ? 2 : 0;
      config.water = water;
      config.tilt = tilt;
      config.revision = revision;
      config.received = millis();
      unsigned long remaining = response["manualRemainingMs"] | 0UL;
      config.lease = min(remaining, 15000UL);
      portENTER_CRITICAL(&exchangeMux);
      remoteSettings = config;
      portEXIT_CRITICAL(&exchangeMux);
      Serial.printf("WEB CONTROL mode=%s water=%.1f tilt=%.1f revision=%lld\n", mode, water, tilt, (long long)revision);
    } else Serial.println("WEB: invalid command response; giu cau hinh an toan");
  }
  if (code <= 0) client.stop();
  http.end();
}

void webTask(void *param) {
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  for (;;) {
    sendWebStatus();
    vTaskDelay(pdMS_TO_TICKS(2000));
  }
}

// =================================================
// DIEU KHIEN MAY BOM (CHONG NHIEU)
// - Bat bom khi muc nuoc vuot nguong lien tuc PUMP_DELAY_TIME.
// - Tat bom khi nuoc ha xuong duoi PUMP_OFF_PERCENT (hysteresis).
// - Giua 2 lan dong/cat relay phai cach nhau >= PUMP_MIN_SWITCH.
// - Tat khan cap (loi cam bien) thi bo qua gioi han thoi gian.
// - Sau moi lan dong/cat: bo qua cam bien mot luc, khoi phuc I2C/LCD.
// Sat lo don thuan khong kich bom.
// =================================================
void setPump(bool on, bool force = false) {
  if (pumpRunning == on) {
    return;
  }

  if (!force && lastPumpSwitch != 0 &&
      millis() - lastPumpSwitch < PUMP_MIN_SWITCH) {
    return;
  }

  digitalWrite(PUMP_RELAY_PIN, on ? HIGH : LOW);
  pumpRunning = on;
  lastPumpSwitch = millis();

  Serial.println(on ? "DA BAT MAY BOM" : "DA TAT MAY BOM");

  // Cho xung nhieu do dong/cat tat roi khoi phuc LCD, I2C, MPU
  delay(50);
  recoverI2C();

  noiseBlankUntil = millis() + NOISE_BLANK_TIME;
}

void updatePump() {
  // Loi cam bien / chua calib: tat bom an toan ngay lap tuc
  if (!calibrated || distanceError || !distanceOK) {
    if (pumpRunning) {
      setPump(false, true);
    }
    pumpDelayTiming = false;
    return;
  }

  if (remotePumpMode == 2) {
    setPump(false, true);
    pumpDelayTiming = false;
    return;
  }
  if (remotePumpMode == 1) {
    setPump(true);
    return;
  }
  // Dang chay: chi tat khi nuoc xuong duoi nguong tat
  if (pumpRunning) {
    if (waterPercent < PUMP_OFF_PERCENT) {
      setPump(false);
      pumpDelayTiming = false;
    }
    return;
  }

  // Nuoc chua vuot nguong: khong dem
  if (waterPercent <= WATER_ALARM_PERCENT) {
    pumpDelayTiming = false;
    return;
  }

  // Muc nuoc vuot nguong: bat dau dem thoi gian
  if (!pumpDelayTiming) {
    pumpWarningStartTime = millis();
    pumpDelayTiming = true;
    Serial.println("MUC NUOC VUOT NGUONG - BAT DAU DEM THOI GIAN BAT BOM");
  }

  // Chi bat bom sau khi canh bao lu keo dai lien tuc
  if (millis() - pumpWarningStartTime >= PUMP_DELAY_TIME) {
    setPump(true);
  }
}

// =================================================
// SETUP
// =================================================
void setup() {
  // Dat muc an toan cho relay TRUOC khi cau hinh chan OUTPUT
  digitalWrite(PUMP_RELAY_PIN, LOW);
  pinMode(PUMP_RELAY_PIN, OUTPUT);
  digitalWrite(PUMP_RELAY_PIN, LOW);

  Serial.begin(115200);
  delay(100);
  printResetReason();

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_RED, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  digitalWrite(TRIG_PIN, LOW);
  digitalWrite(LED_GREEN, LOW);
  digitalWrite(LED_RED, LOW);
  digitalWrite(BUZZER_PIN, LOW);

  i2cStart();

  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.print("KHOI DONG...");

  // ---- WiFi (lam truoc de loi MPU khong chan ket noi) ----
  lcd.clear();
  lcd.print("KET NOI WIFI");

  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, pass);
  lastWifiTry = millis();

  Serial.print("Dang ket noi Wi-Fi: ");
  Serial.println(ssid);
  unsigned long wifiStart = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - wifiStart < 10000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    wifiWasConnected = true;
    Serial.print("WIFI CONNECTED, IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("WIFI CHUA KET NOI - se tu thu lai lien tuc");
  }

  // Blynk la ket noi rieng; website van gui duoc neu Blynk mat ket noi.
  Blynk.config(BLYNK_AUTH_TOKEN);
  if (WiFi.status() == WL_CONNECTED) {
    Blynk.connect(3000);
  }

  timer.setInterval(1000L, sendBlynkData);
  xTaskCreatePinnedToCore(
    webTask, "webTask", 20480, NULL, 1, NULL, 0);
  timer.setInterval(10000L, reconnectBlynk);

  // Bat watchdog sau khi phan khoi dong (WiFi/Blynk) da xong
  setupWatchdog();

  // ---- Danh thuc MPU6050 ----
  if (!wakeMPU()) {
    mpuError = true;

    lcd.clear();
    lcd.print("LOI MPU6050");

    return;
  }

  startTime = millis();
  lastLcdRefresh = millis();
  lastLcdHealth = millis();

  lcd.clear();
  lcd.print("DANG CALIB...");
  lcd.setCursor(0, 1);
  lcd.print("GIU YEN CAM BIEN");

  Serial.println("Bat dau calib MPU6050 va HC-SR04");
}


// =================================================
// LOOP
// =================================================
void loop() {
  esp_task_wdt_reset(); // bao cho watchdog biet chuong trinh van song

  publishTelemetry();
  applyRemoteSettings();
  maintainWiFi();

  // Blynk.run() co the chan vai giay khi mat mang -> chi chay khi co WiFi,
  // de cam bien, coi, bom van hoat dong binh thuong luc mat WiFi.
  if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
    Blynk.run();
  }
  timer.run();

  unsigned long now = millis();

  // Kiem tra / khoi phuc LCD + I2C (chong nhieu tu relay, dong co)
  checkLcdHealth();

  if (mpuError) {
    digitalWrite(LED_GREEN, LOW);
    digitalWrite(LED_RED, HIGH);
    digitalWrite(BUZZER_PIN, buzzerEnabled ? HIGH : LOW);
    return;
  }

  // ================= CALIB =================
  if (!calibrated) {
    if (now - lastSensorTime >= SENSOR_INTERVAL) {
      lastSensorTime = now;

      float x, y;

      if (readAngles(x, y)) {
        sumX += x;
        sumY += y;
        mpuSamples++;
      }

      float d = readDistance();

      if (d > 0) {
        distanceSum += d;
        distanceSamples++;
      }
    }

    if (now - lastLcdTime >= LCD_INTERVAL) {
      lastLcdTime = now;
      updateLCD();
    }

    if (now - startTime >= CALIB_TIME) {
      if (mpuSamples > 0 && distanceSamples > 0) {
        offsetX = sumX / mpuSamples;
        offsetY = sumY / mpuSamples;
        distanceBaseline = distanceSum / distanceSamples;

        if (distanceBaseline > 0) {
          calibrated = true;

          waterPercent = 0;
          waterDisplayPercent = 0;
          lastReportedLevel = 0;
          lastAlertState = 0;

          // Cam bien da hoat dong tot luc calib
          distanceOK = true;
          mpuOK = true;
          distanceError = false;
          distFailCount = 0;
          mpuFailCount = 0;
          landslideCount = 0;

          Serial.print("Khoang cach moc: ");
          Serial.print(distanceBaseline);
          Serial.println(" cm");

          Serial.println("Calib thanh cong!");

          lcd.clear();
        } else {
          distanceError = true;
        }
      } else {
        distanceError = true;
      }

      if (!calibrated) {
        lcd.clear();
        lcd.print("CALIB THAT BAI");
        lcd.setCursor(0, 1);
        lcd.print("KIEM TRA SENSOR");

        digitalWrite(LED_GREEN, LOW);
        digitalWrite(LED_RED, HIGH);
        digitalWrite(BUZZER_PIN, buzzerEnabled ? HIGH : LOW);
      }
    }

    return;
  }

  // ================= DOC CAM BIEN =================
  // Bo qua trong NOISE_BLANK_TIME sau khi relay dong/cat (nhieu manh nhat)
  bool blanking = (long)(now - noiseBlankUntil) < 0;

  if (!blanking && now - lastSensorTime >= SENSOR_INTERVAL) {
    lastSensorTime = now;

    // ---------- HC-SR04 (loc trung vi + chi bao loi sau nhieu lan hong) ----------
    float d = readDistanceFiltered();

    if (d > 0) {
      distanceNow = d;
      distFailCount = 0;
      distanceOK = true;
    } else {
      distFailCount++;
      if (distFailCount >= SENSOR_FAIL_LIMIT) {
        distanceOK = false;
      }
    }
    distanceError = !distanceOK;

    if (distanceOK) {
      // Muc nuoc thuc te
      waterPercent =
        (distanceBaseline - distanceNow)
        / distanceBaseline * 100.0;

      if (waterPercent < 0) {
        waterPercent = 0;
      }

      if (waterPercent > 100) {
        waterPercent = 100;
      }

      // LCD va V0 chi hien thi theo bac 10%
      waterDisplayPercent =
        ((int)(waterPercent / 10.0)) * 10;

      // Bao dong theo gia tri thuc te
      highWater = waterPercent > WATER_ALARM_PERCENT;

      // Thong bao cac moc 10% tren Serial
      int currentLevel =
        ((int)(waterPercent / 10.0)) * 10;

      if (currentLevel > lastReportedLevel) {
        for (
          int level = lastReportedLevel + 10;
          level <= currentLevel;
          level += 10
        ) {
          Serial.print("MUC NUOC DAT ");
          Serial.print(level);
          Serial.println("%");
        }

        lastReportedLevel = currentLevel;
      }

      if (currentLevel < lastReportedLevel) {
        lastReportedLevel = currentLevel;
      }
    }

    // ---------- MPU6050 (chi bao loi / sat lo sau nhieu mau lien tiep) ----------
    float x, y;
    bool readOk = readAngles(x, y);

    if (readOk) {
      mpuFailCount = 0;
      mpuOK = true;

      deviationX = x - offsetX;
      deviationY = y - offsetY;

      bool overLimit =
        fabs(deviationX) > ANGLE_LIMIT ||
        fabs(deviationY) > ANGLE_LIMIT;

      if (overLimit) {
        if (landslideCount < LANDSLIDE_CONFIRM) {
          landslideCount++;
        }
      } else {
        landslideCount = 0;
      }

      landslide = landslideCount >= LANDSLIDE_CONFIRM;
    } else {
      mpuFailCount++;

      if (mpuFailCount >= SENSOR_FAIL_LIMIT) {
        mpuOK = false;
        landslide = false;
        landslideCount = 0;
      }

      // Hong nhieu lan -> thu khoi phuc bus I2C va danh thuc lai MPU
      if (mpuFailCount == SENSOR_FAIL_LIMIT * 3) {
        Serial.println("MPU HONG LIEN TUC -> KHOI PHUC I2C");
        recoverI2C();
      }
    }
  }

  // ================= DIEU KHIEN MAY BOM =================
  updatePump();

  // ================= EVENT NOTIFICATION =================
  checkAndSendEvent();

  // ================= LED VA COI =================
  bool sensorError = distanceError || !mpuOK;

  bool danger =
    sensorError ||
    highWater ||
    landslide;

  digitalWrite(LED_GREEN, danger ? LOW : HIGH);
  digitalWrite(LED_RED, danger ? HIGH : LOW);
  digitalWrite(BUZZER_PIN, danger && buzzerEnabled ? HIGH : LOW);

  // ================= LCD =================
  if (now - lastLcdTime >= LCD_INTERVAL) {
    lastLcdTime = now;
    updateLCD();
  }

  // ================= SERIAL =================
  if (now - lastSerialTime >= 500) {
    lastSerialTime = now;

    Serial.print("Moc: ");
    Serial.print(distanceBaseline);
    Serial.print(" cm | Hien tai: ");
    Serial.print(distanceNow);
    Serial.print(" cm | Muc nuoc thuc: ");
    Serial.print(waterPercent);
    Serial.print("% | LCD/Blynk V0: ");
    Serial.print(waterDisplayPercent);
    Serial.print("% | Lech X: ");
    Serial.print(deviationX);
    Serial.print(" | Lech Y: ");
    Serial.print(deviationY);
    Serial.print(" | Bom: ");
    Serial.print(pumpRunning ? "BAT" : "TAT");
    Serial.print(" | Trang thai: ");
    Serial.println(danger ? "CANH BAO" : "BINH THUONG");
  }
}