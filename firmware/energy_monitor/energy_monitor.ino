#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// =====================================================
// Wi-Fi ayarları
// =====================================================

// Private network configuration is intentionally excluded from version control.
#include "secrets.h"

// If station mode fails, the ESP32 starts a local access point.
const char* AP_SSID = "ESP32-Energy-Monitor";

// =====================================================
// Pin ayarları
// =====================================================
const int ACS_PIN = 34;
const int RELAY_PIN = 33;
const int BUZZER_PIN = 27;
const int RED_LED_PIN = 14;
const int GREEN_LED_PIN = 12;
const int BUTTON_PIN = 25;
// =====================================================
// Sistem ayarları
// =====================================================
const float SUPPLY_VOLTAGE = 12.0;

// ACS712-5A modeli için yaklaşık 185 mV/A.
// ACS712-20A kullanıyorsanız 0.100,
// ACS712-30A kullanıyorsanız 0.066 yapın.
const float ACS_SENSITIVITY = 0.185;

// Alarm akım limiti
// Fanın ilk kalkış akımı nominal değerden yüksek olabilir.
const float CURRENT_LIMIT = 0.16;

// Fan açıldıktan sonra bu süre boyunca kalkış akımı alarm sayılmaz.
const unsigned long STARTUP_IGNORE_MS = 2500;

// Küçük ölçüm gürültülerini sıfır kabul et.
const float CURRENT_NOISE_LIMIT = 0.020;

// Transistör üzerinden sürülen röle bobini ayarı.
// NPN transistör kullanıldığında genellikle HIGH = röle bobini aktif olur.
// Röle tersi çalışıyorsa false yapın.
const bool RELAY_COIL_ACTIVE_HIGH = true;

// Yük COM-NC uçlarına bağlı.
// NC bağlantıda bobin PASİFKEN fan çalışır, bobin AKTİFKEN fan durur.
const bool LOAD_CONNECTED_TO_NC = true;

// ACS712 çıkışında direnç bölücü kullanılıyorsa true.
//
// Örnek:
// ACS712 OUT ---- 1kΩ ---- GPIO34
//                         |
//                        2kΩ
//                         |
//                        GND
//
// 1kΩ üst, 2kΩ alt dirençte:
// Gerçek sensör voltajı = ADC voltajı × 1.5
const bool USE_VOLTAGE_DIVIDER = true;
const float VOLTAGE_DIVIDER_RATIO = 1.50;

// =====================================================
// Nesneler
// =====================================================

LiquidCrystal_I2C lcd(0x27, 16, 2);
WebServer server(80);

// =====================================================
// Ölçüm değişkenleri
// =====================================================

float zeroVoltageCoilActive = 2.50;
float zeroVoltageCoilPassive = 2.50;

// Son sensör voltajını tanı ve hata kontrolü için saklar.
float lastSensorVoltage = 2.50;

float currentAmp = 0.0;
float powerWatt = 0.0;
float energyWh = 0.0;

bool relayOn = false;
bool alarmActive = false;
bool buzzerMuted = false;
bool automaticMode = true;

unsigned long previousMeasurementTime = 0;
unsigned long previousEnergyTime = 0;
unsigned long previousLCDTime = 0;
unsigned long previousSerialTime = 0;

// Yükün en son açıldığı zaman.
// Fanın kalkış akımının yanlış alarm üretmesini engeller.
unsigned long loadTurnedOnAt = 0;

// =====================================================
// Buton değişkenleri
// =====================================================

bool lastButtonReading = HIGH;
bool stableButtonState = HIGH;

unsigned long lastDebounceTime = 0;
unsigned long firstClickTime = 0;

int buttonClickCount = 0;

const unsigned long DEBOUNCE_DELAY = 40;
const unsigned long DOUBLE_CLICK_INTERVAL = 500;

// =====================================================
// HTML web sayfası
// =====================================================

const char WEB_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="tr">
<head>
  <meta charset="UTF-8">
  <meta
    name="viewport"
    content="width=device-width, initial-scale=1.0"
  >

  <title>ESP32 Enerji İzleme</title>

  <style>
    * {
      box-sizing: border-box;
    }

    body {
      margin: 0;
      min-height: 100vh;
      font-family: Arial, Helvetica, sans-serif;
      background:
        linear-gradient(135deg, #0f172a, #172554, #0f766e);
      color: white;
    }

    .container {
      width: min(1100px, 92%);
      margin: auto;
      padding: 30px 0 50px;
    }

    h1 {
      margin-bottom: 6px;
      font-size: clamp(25px, 5vw, 42px);
    }

    .subtitle {
      margin-top: 0;
      margin-bottom: 28px;
      color: #cbd5e1;
    }

    .connection {
      display: inline-block;
      margin-bottom: 20px;
      padding: 8px 14px;
      border-radius: 50px;
      background: rgba(255, 255, 255, 0.12);
    }

    .grid {
      display: grid;
      grid-template-columns:
        repeat(auto-fit, minmax(190px, 1fr));
      gap: 16px;
    }

    .card {
      padding: 22px;
      border: 1px solid rgba(255, 255, 255, 0.17);
      border-radius: 18px;
      background: rgba(255, 255, 255, 0.10);
      backdrop-filter: blur(10px);
      box-shadow: 0 10px 30px rgba(0, 0, 0, 0.20);
    }

    .card-title {
      margin-bottom: 12px;
      font-size: 14px;
      color: #cbd5e1;
    }

    .value {
      font-size: 31px;
      font-weight: bold;
    }

    .unit {
      margin-left: 4px;
      font-size: 16px;
      color: #94a3b8;
    }

    .status-panel {
      margin-top: 20px;
    }

    .status-row {
      display: flex;
      flex-wrap: wrap;
      gap: 12px;
      align-items: center;
      justify-content: space-between;
      margin: 10px 0;
      padding: 12px 0;
      border-bottom: 1px solid rgba(255, 255, 255, 0.10);
    }

    .badge {
      display: inline-block;
      padding: 7px 13px;
      border-radius: 50px;
      font-weight: bold;
    }

    .normal {
      background: #16a34a;
    }

    .danger {
      background: #dc2626;
    }

    .off {
      background: #475569;
    }

    .warning {
      background: #ca8a04;
    }

    .controls {
      display: flex;
      flex-wrap: wrap;
      gap: 12px;
      margin-top: 22px;
    }

    button {
      min-width: 145px;
      padding: 13px 18px;
      border: 0;
      border-radius: 12px;
      font-size: 15px;
      font-weight: bold;
      cursor: pointer;
      transition: transform 0.15s, opacity 0.15s;
    }

    button:hover {
      transform: translateY(-2px);
      opacity: 0.90;
    }

    .btn-on {
      background: #22c55e;
      color: #052e16;
    }

    .btn-off {
      background: #ef4444;
      color: white;
    }

    .btn-reset {
      background: #f59e0b;
      color: #451a03;
    }

    .btn-mode {
      background: #38bdf8;
      color: #082f49;
    }

    .btn-mute {
      background: #a78bfa;
      color: #2e1065;
    }

    .message {
      min-height: 24px;
      margin-top: 18px;
      color: #bfdbfe;
    }

    footer {
      margin-top: 30px;
      text-align: center;
      font-size: 13px;
      color: #94a3b8;
    }

    @media (max-width: 600px) {
      .controls button {
        width: 100%;
      }

      .status-row {
        align-items: flex-start;
        flex-direction: column;
      }
    }
  </style>
</head>

<body>
  <main class="container">
    <h1>Smart Energy Monitor</h1>

    <p class="subtitle">
      ESP32 tabanlı enerji izleme ve yük kontrol sistemi
    </p>

    <div id="connection" class="connection">
      ESP32'ye bağlanıyor...
    </div>

    <section class="grid">
      <div class="card">
        <div class="card-title">Akım</div>

        <div>
          <span id="current" class="value">0.000</span>
          <span class="unit">A</span>
        </div>
      </div>

      <div class="card">
        <div class="card-title">Güç</div>

        <div>
          <span id="power" class="value">0.00</span>
          <span class="unit">W</span>
        </div>
      </div>

      <div class="card">
        <div class="card-title">Enerji</div>

        <div>
          <span id="energy" class="value">0.000</span>
          <span class="unit">Wh</span>
        </div>
      </div>

      <div class="card">
        <div class="card-title">Besleme Gerilimi</div>

        <div>
          <span id="voltage" class="value">12.0</span>
          <span class="unit">V</span>
        </div>
      </div>
    </section>

    <section class="card status-panel">
      <h2>Sistem durumu</h2>

      <div class="status-row">
        <span>Genel durum</span>
        <span id="systemStatus" class="badge off">Bekleniyor</span>
      </div>

      <div class="status-row">
        <span>Fan / yük</span>
        <span id="relayStatus" class="badge off">Kapalı</span>
      </div>

      <div class="status-row">
        <span>Kontrol modu</span>
        <span id="modeStatus" class="badge off">Otomatik</span>
      </div>

      <div class="status-row">
        <span>Buzzer</span>
        <span id="buzzerStatus" class="badge off">Aktif</span>
      </div>

      <div class="status-row">
        <span>Akım limiti</span>
        <strong>
          <span id="limit">0.16</span> A
        </strong>
      </div>

      <div class="controls">
        <button class="btn-on" onclick="sendCommand('/relay/on')">
          Yükü Aç
        </button>

        <button class="btn-off" onclick="sendCommand('/relay/off')">
          Yükü Kapat
        </button>

        <button class="btn-reset" onclick="sendCommand('/alarm/reset')">
          Alarmı Sıfırla
        </button>

        <button class="btn-mode" onclick="sendCommand('/mode/toggle')">
          Modu Değiştir
        </button>

        <button class="btn-mute" onclick="sendCommand('/buzzer/toggle')">
          Buzzer Aç / Kapat
        </button>
      </div>

      <div id="message" class="message"></div>
    </section>

    <footer>
      ESP32 Smart Energy Monitoring and Device Control System
    </footer>
  </main>

  <script>
    async function updateData() {
      try {
        const response = await fetch('/api/status', {
          cache: 'no-store'
        });

        if (!response.ok) {
          throw new Error('ESP32 cevap vermedi.');
        }

        const data = await response.json();

        document.getElementById('current').textContent =
          Number(data.current).toFixed(3);

        document.getElementById('power').textContent =
          Number(data.power).toFixed(2);

        document.getElementById('energy').textContent =
          Number(data.energy).toFixed(3);

        document.getElementById('voltage').textContent =
          Number(data.voltage).toFixed(1);

        document.getElementById('limit').textContent =
          Number(data.currentLimit).toFixed(2);

        updateBadge(
          'relayStatus',
          data.relayOn ? 'Açık' : 'Kapalı',
          data.relayOn ? 'normal' : 'off'
        );

        updateBadge(
          'systemStatus',
          data.alarmActive ? 'Alarm' : 'Normal',
          data.alarmActive ? 'danger' : 'normal'
        );

        updateBadge(
          'modeStatus',
          data.automaticMode ? 'Otomatik' : 'Manuel',
          data.automaticMode ? 'normal' : 'warning'
        );

        updateBadge(
          'buzzerStatus',
          data.buzzerMuted ? 'Sessiz' : 'Aktif',
          data.buzzerMuted ? 'off' : 'normal'
        );

        document.getElementById('connection').textContent =
          'ESP32 bağlantısı aktif';

        document.getElementById('connection').style.background =
          'rgba(34, 197, 94, 0.25)';
      } catch (error) {
        document.getElementById('connection').textContent =
          'ESP32 bağlantısı kesildi';

        document.getElementById('connection').style.background =
          'rgba(239, 68, 68, 0.30)';
      }
    }

    function updateBadge(id, text, className) {
      const element = document.getElementById(id);

      element.textContent = text;
      element.className = 'badge ' + className;
    }

    async function sendCommand(url) {
      const message = document.getElementById('message');

      try {
        const response = await fetch(url, {
          method: 'POST'
        });

        const data = await response.json();

        message.textContent = data.message;

        await updateData();
      } catch (error) {
        message.textContent = 'Komut gönderilemedi.';
      }
    }

    updateData();
    setInterval(updateData, 1000);
  </script>
</body>
</html>
)rawliteral";

// =====================================================
// Röle kontrol fonksiyonları
// =====================================================

void writeRelayCoil(bool coilActive) {
  int pinValue;

  if (RELAY_COIL_ACTIVE_HIGH) {
    pinValue = coilActive ? HIGH : LOW;
  } else {
    pinValue = coilActive ? LOW : HIGH;
  }

  digitalWrite(RELAY_PIN, pinValue);

  Serial.print("Role bobini: ");
  Serial.print(coilActive ? "AKTIF" : "PASIF");
  Serial.print(" | GPIO33: ");
  Serial.println(pinValue == HIGH ? "HIGH" : "LOW");
}

void writeLoadState(bool loadOn) {
  bool coilActive;

  if (LOAD_CONNECTED_TO_NC) {
    // NC: bobin pasifken kontak kapalıdır ve yük çalışır.
    coilActive = !loadOn;
  } else {
    // NO: bobin aktifken kontak kapanır ve yük çalışır.
    coilActive = loadOn;
  }

  writeRelayCoil(coilActive);

  Serial.print("Yuk durumu: ");
  Serial.println(loadOn ? "ACIK" : "KAPALI");
}

void setRelay(bool turnOn) {
  // Alarm aktifse yükün tekrar açılmasına izin verme.
  if (turnOn && alarmActive) {
    Serial.println("Yuk acilamadi: alarm aktif.");
    return;
  }

  bool previousState = relayOn;
  relayOn = turnOn;

  writeLoadState(relayOn);

  if (relayOn && !previousState) {
    loadTurnedOnAt = millis();
  }

  if (!relayOn) {
    currentAmp = 0.0;
    powerWatt = 0.0;
  }
}

// =====================================================
// Alarm fonksiyonları
// =====================================================

void activateAlarm() {
  if (alarmActive) {
    return;
  }

  alarmActive = true;
  relayOn = false;

  writeLoadState(false);

  currentAmp = 0.0;
  powerWatt = 0.0;

  digitalWrite(RED_LED_PIN, HIGH);
  digitalWrite(GREEN_LED_PIN, LOW);

  if (!buzzerMuted) {
    digitalWrite(BUZZER_PIN, HIGH);
  }

  Serial.println("ALARM: Akim limiti asildi!");
}

void resetAlarm() {
  alarmActive = false;
  buzzerMuted = false;

  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(RED_LED_PIN, LOW);
  digitalWrite(GREEN_LED_PIN, HIGH);

  setRelay(false);

  Serial.println("Alarm sifirlandi.");
}

void updateOutputs() {
  if (alarmActive) {
    digitalWrite(RED_LED_PIN, HIGH);
    digitalWrite(GREEN_LED_PIN, LOW);

    if (buzzerMuted) {
      digitalWrite(BUZZER_PIN, LOW);
    } else {
      digitalWrite(BUZZER_PIN, HIGH);
    }
  } else {
    digitalWrite(RED_LED_PIN, LOW);
    digitalWrite(GREEN_LED_PIN, HIGH);
    digitalWrite(BUZZER_PIN, LOW);
  }
}

// =====================================================
// ACS712 ölçüm fonksiyonları
// =====================================================

float readSensorVoltage() {
  const int sampleCount = 300;

  uint64_t voltageSum = 0;

  for (int i = 0; i < sampleCount; i++) {
    voltageSum += analogReadMilliVolts(ACS_PIN);
    delayMicroseconds(200);
  }

  float adcVoltage =
    (voltageSum / static_cast<float>(sampleCount)) / 1000.0;

  if (USE_VOLTAGE_DIVIDER) {
    adcVoltage *= VOLTAGE_DIVIDER_RATIO;
  }

  return adcVoltage;
}

float averageSensorVoltage(int sampleCount) {
  float sum = 0.0;

  for (int i = 0; i < sampleCount; i++) {
    sum += readSensorVoltage();
    delay(2);
  }

  return sum / sampleCount;
}

bool relayCoilIsActive() {
  int pinValue = digitalRead(RELAY_PIN);

  if (RELAY_COIL_ACTIVE_HIGH) {
    return pinValue == HIGH;
  }

  return pinValue == LOW;
}

void calibrateACS712() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("FANI AYIRIN");
  lcd.setCursor(0, 1);
  lcd.print("Kalibrasyon...");

  Serial.println();
  Serial.println("ACS712 iki durumlu kalibrasyon basliyor.");
  Serial.println(
    "ONEMLI: Kalibrasyon boyunca fan/yuk ACS712 akim hattindan "
    "fiziksel olarak ayrilmis olmali."
  );

  // Kalibrasyonda yükün yazılımsal durumu kapalı kabul edilir.
  relayOn = false;

  // 1) Röle bobini aktifken: NC kontağı açık, yük kapalı.
  writeRelayCoil(true);
  delay(1500);
  zeroVoltageCoilActive = averageSensorVoltage(80);

  // 2) Röle bobini pasifken: NC kontağı kapalı.
  // Fan fiziksel olarak ayrıldığı için bu durumda da akım sıfırdır.
  writeRelayCoil(false);
  delay(1500);
  zeroVoltageCoilPassive = averageSensorVoltage(80);

  // Kalibrasyon sonunda yük güvenli biçimde kapalı kalsın.
  writeRelayCoil(true);
  relayOn = false;

  lastSensorVoltage = zeroVoltageCoilActive;
  currentAmp = 0.0;
  powerWatt = 0.0;

  Serial.print("Zero voltage (bobin aktif): ");
  Serial.print(zeroVoltageCoilActive, 4);
  Serial.println(" V");

  Serial.print("Zero voltage (bobin pasif): ");
  Serial.print(zeroVoltageCoilPassive, 4);
  Serial.println(" V");

  Serial.print("Bobin kaynakli fark: ");
  Serial.print(
    fabs(zeroVoltageCoilActive - zeroVoltageCoilPassive) * 1000.0,
    1
  );
  Serial.println(" mV");

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Kalibrasyon OK");
  lcd.setCursor(0, 1);
  lcd.print("Fan baglanabilir");

  delay(2000);
}

float measureCurrent() {
  lastSensorVoltage = readSensorVoltage();

  if (!relayOn) {
    const float ZERO_TRACKING_FACTOR = 0.05;

    zeroVoltageCoilActive =
      zeroVoltageCoilActive * (1.0 - ZERO_TRACKING_FACTOR) +
      lastSensorVoltage * ZERO_TRACKING_FACTOR;

    return 0.0;
  }

  /*
    Yük açıkken NC kullanıldığı için röle bobini pasiftir.
    Ölçüm, bobin pasifken kalibre edilmiş gerçek sıfır voltajına göre yapılır.
  */
  float voltageDifference =
    fabs(lastSensorVoltage - zeroVoltageCoilPassive);

  float measuredCurrent =
    voltageDifference / ACS_SENSITIVITY;

  // Yalnızca küçük ADC/ACS712 gürültüsü sıfır kabul edilir.
  if (measuredCurrent < CURRENT_NOISE_LIMIT) {
    measuredCurrent = 0.0;
  }

  return measuredCurrent;
}

// =====================================================
// Enerji hesabı
// =====================================================

void updateEnergy() {
  unsigned long currentTime = millis();

  if (previousEnergyTime == 0) {
    previousEnergyTime = currentTime;
    return;
  }

  unsigned long elapsedMilliseconds =
    currentTime - previousEnergyTime;

  previousEnergyTime = currentTime;

  if (!relayOn || currentAmp <= CURRENT_NOISE_LIMIT) {
    return;
  }

  float elapsedHours =
    elapsedMilliseconds / 3600000.0;

  energyWh += powerWatt * elapsedHours;
}

// =====================================================
// LCD fonksiyonları
// =====================================================

void updateLCD() {
  if (millis() - previousLCDTime < 1000) {
    return;
  }

  previousLCDTime = millis();

  lcd.clear();

  if (alarmActive) {
    lcd.setCursor(0, 0);
    lcd.print("ALARM! I:");
    lcd.print(currentAmp, 2);
    lcd.print("A");

    lcd.setCursor(0, 1);
    lcd.print("YUK KAPATILDI");

    return;
  }

  lcd.setCursor(0, 0);
  lcd.print("I:");
  lcd.print(currentAmp, 2);
  lcd.print("A ");

  lcd.print("P:");
  lcd.print(powerWatt, 1);

  lcd.setCursor(0, 1);
  lcd.print("E:");
  lcd.print(energyWh, 2);
  lcd.print("Wh ");

  lcd.print(relayOn ? "ON" : "OFF");
}

// =====================================================
// Buton kontrolü
// =====================================================

void processButtonClicks() {
  bool currentReading = digitalRead(BUTTON_PIN);

  if (currentReading != lastButtonReading) {
    lastDebounceTime = millis();
  }

  if (millis() - lastDebounceTime > DEBOUNCE_DELAY) {
    if (currentReading != stableButtonState) {
      stableButtonState = currentReading;

      if (stableButtonState == LOW) {
        buttonClickCount++;

        if (buttonClickCount == 1) {
          firstClickTime = millis();
        }
      }
    }
  }

  lastButtonReading = currentReading;

  if (
    buttonClickCount > 0 &&
    millis() - firstClickTime > DOUBLE_CLICK_INTERVAL
  ) {
    if (buttonClickCount == 1) {
      buzzerMuted = !buzzerMuted;

      Serial.print("Buzzer sessiz modu: ");
      Serial.println(buzzerMuted ? "ACIK" : "KAPALI");
    } else {
      resetAlarm();
      Serial.println("Cift tik: alarm sifirlandi.");
    }

    buttonClickCount = 0;
  }
}

// =====================================================
// JSON oluşturma
// =====================================================

String createStatusJSON() {
  String json = "{";

  json += "\"current\":";
  json += String(currentAmp, 3);
  json += ",";

  json += "\"power\":";
  json += String(powerWatt, 2);
  json += ",";

  json += "\"energy\":";
  json += String(energyWh, 4);
  json += ",";

  json += "\"voltage\":";
  json += String(SUPPLY_VOLTAGE, 1);
  json += ",";

  json += "\"zeroVoltage\":";
  json += String(
    relayCoilIsActive()
      ? zeroVoltageCoilActive
      : zeroVoltageCoilPassive,
    4
  );
  json += ",";

  json += "\"sensorVoltage\":";
  json += String(lastSensorVoltage, 4);
  json += ",";

  json += "\"currentLimit\":";
  json += String(CURRENT_LIMIT, 2);
  json += ",";

  json += "\"relayOn\":";
  json += relayOn ? "true" : "false";
  json += ",";

  json += "\"alarmActive\":";
  json += alarmActive ? "true" : "false";
  json += ",";

  json += "\"buzzerMuted\":";
  json += buzzerMuted ? "true" : "false";
  json += ",";

  json += "\"automaticMode\":";
  json += automaticMode ? "true" : "false";

  json += "}";

  return json;
}

// =====================================================
// Web endpoint'leri
// =====================================================

void setupWebServer() {
  server.on("/", HTTP_GET, []() {
    server.send_P(200, "text/html; charset=utf-8", WEB_PAGE);
  });

  server.on("/api/status", HTTP_GET, []() {
    server.send(
      200,
      "application/json",
      createStatusJSON()
    );
  });

  server.on("/relay/on", HTTP_POST, []() {
    if (alarmActive) {
      server.send(
        409,
        "application/json",
        "{\"message\":\"Alarm aktif. Önce alarmı sıfırlayın.\"}"
      );

      return;
    }

    setRelay(true);

    server.send(
      200,
      "application/json",
      "{\"message\":\"Yük açıldı.\"}"
    );
  });

  server.on("/relay/off", HTTP_POST, []() {
    setRelay(false);

    server.send(
      200,
      "application/json",
      "{\"message\":\"Yük kapatıldı.\"}"
    );
  });

  server.on("/alarm/reset", HTTP_POST, []() {
    resetAlarm();

    server.send(
      200,
      "application/json",
      "{\"message\":\"Alarm sıfırlandı.\"}"
    );
  });

  // Historical endpoint is deliberately disabled in the portfolio version.
  // Calibration changes the relay state and requires physical supervision.
  server.on("/sensor/calibrate", HTTP_POST, []() {
    server.send(
      403,
      "application/json",
      "{\"message\":\"Uzaktan kalibrasyon devre disi.\"}"
    );
  });

  server.on("/mode/toggle", HTTP_POST, []() {
    automaticMode = !automaticMode;

    String message = automaticMode
      ? "Otomatik mod açıldı."
      : "Manuel mod açıldı.";

    server.send(
      200,
      "application/json",
      "{\"message\":\"" + message + "\"}"
    );
  });

  server.on("/buzzer/toggle", HTTP_POST, []() {
    buzzerMuted = !buzzerMuted;

    String message = buzzerMuted
      ? "Buzzer sessize alındı."
      : "Buzzer aktif edildi.";

    server.send(
      200,
      "application/json",
      "{\"message\":\"" + message + "\"}"
    );
  });

  server.onNotFound([]() {
    server.send(
      404,
      "application/json",
      "{\"message\":\"Sayfa bulunamadı.\"}"
    );
  });

  server.begin();

  Serial.println("Web sunucusu baslatildi.");
}

// =====================================================
// Wi-Fi bağlantısı
// =====================================================
void connectWiFi() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("WiFi baglaniyor");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.println();
  Serial.print("Wi-Fi baglantisi bekleniyor");

  unsigned long connectionStart = millis();

  while (
    WiFi.status() != WL_CONNECTED &&
    millis() - connectionStart < 15000
  ) {
    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.println("Wi-Fi baglantisi basarili.");

    Serial.print("ESP32 IP adresi: ");
    Serial.println(WiFi.localIP());

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi baglandi");

    lcd.setCursor(0, 1);
    lcd.print(WiFi.localIP());

    delay(3000);

    return;
  }

  // Modeme bağlanamazsa Access Point aç.
  Serial.println();
  Serial.println("Modeme baglanilamadi.");
  Serial.println("ESP32 Access Point aciliyor.");

  WiFi.disconnect(true);
  delay(500);

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);

  Serial.print("ESP32 Wi-Fi adi: ");
  Serial.println(AP_SSID);

  Serial.print("ESP32 AP IP adresi: ");
  Serial.println(WiFi.softAPIP());

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("AP:");
  lcd.print(AP_SSID);

  lcd.setCursor(0, 1);
  lcd.print(WiFi.softAPIP());

  delay(3000);
}

// =====================================================
// Setup
// =====================================================
void setup() {
  Serial.begin(115200);

  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(RED_LED_PIN, OUTPUT);
  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  // Açılışta ve kalibrasyon sırasında fan güvenli biçimde kapalı tutulur.
  writeLoadState(false);

  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(RED_LED_PIN, LOW);
  digitalWrite(GREEN_LED_PIN, HIGH);

  analogReadResolution(12);
  analogSetPinAttenuation(ACS_PIN, ADC_11db);

  Wire.begin(21, 22);

  lcd.init();
  lcd.backlight();

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Smart Energy");
  lcd.setCursor(0, 1);
  lcd.print("Monitor");

  delay(1500);

  calibrateACS712();

  connectWiFi();
  setupWebServer();

  previousEnergyTime = millis();

  // Kalibrasyondan sonra yük kapalı başlar.
  // Fanı bağladıktan sonra web arayüzünden "Yükü Aç" seçilir.
  setRelay(false);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Sistem hazir");

  delay(1000);
}

// =====================================================
// Loop
// =====================================================

void loop() {
  server.handleClient();

  processButtonClicks();
  updateOutputs();

  if (millis() - previousMeasurementTime >= 500) {
    previousMeasurementTime = millis();

    currentAmp = measureCurrent();
    powerWatt = SUPPLY_VOLTAGE * currentAmp;

    updateEnergy();

    bool startupPeriodFinished =
      relayOn &&
      (millis() - loadTurnedOnAt >= STARTUP_IGNORE_MS);

    if (
      automaticMode &&
      startupPeriodFinished &&
      currentAmp > CURRENT_LIMIT
    ) {
      activateAlarm();
    }
  }

  updateLCD();

  if (millis() - previousSerialTime >= 1000) {
    previousSerialTime = millis();

    Serial.print("Akim: ");
    Serial.print(currentAmp, 3);
    Serial.print(" A | Guc: ");
    Serial.print(powerWatt, 2);
    Serial.print(" W | Enerji: ");
    Serial.print(energyWh, 4);
    Serial.print(" Wh | Relay: ");
    Serial.print(relayOn ? "ON" : "OFF");
    Serial.print(" | Alarm: ");
    Serial.println(alarmActive ? "AKTIF" : "NORMAL");
  }
}