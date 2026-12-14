#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>

// ============================================================================
// 1. CONFIGURATION RÉSEAU & MQTT
// ============================================================================
const char* WIFI_SSID     = "Wokwi-GUEST";
const char* WIFI_PASSWORD = "";

const char* MQTT_BROKER   = "broker.hivemq.com";
const int   MQTT_PORT     = 1883;
const char* TOPIC_STATE   = "terrain6-hamza/match/state";
const char* TOPIC_CMD     = "terrain6-hamza/match/cmd";

// ============================================================================
// 2. BROCHES & PARAMÈTRES MATÉRIELS
// ============================================================================
#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

#define DHTPIN  4
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);

// 0: Start/Pause (GPIO 25), 1: Team A (GPIO 26), 2: Team B (GPIO 27), 3: Reset (GPIO 14)
const int BTN_PINS[4] = {25, 26, 27, 14};
const int PIN_BUZZER  = 33;

const unsigned long MATCH_DURATION_SEC  = 90UL * 60UL; // 90:00 (5400 s)
const unsigned long LONG_PRESS_MS       = 650;
const unsigned long DEBOUNCE_MS         = 35;
const unsigned long DHT_INTERVAL_MS     = 2500;
const unsigned long PUBLISH_INTERVAL_MS = 250; // Supervision rapide (250 ms)

// ============================================================================
// 3. ÉTAT DU SYSTÈME
// ============================================================================
WiFiClient espClient;
PubSubClient mqttClient(espClient);

bool isRunning = false;
unsigned long remainingSeconds = MATCH_DURATION_SEC;
int scoreA = 0;
int scoreB = 0;

float temperatureC = NAN;
float humidityPct  = NAN;
unsigned long lastDhtMs = 0;

unsigned long lastTickMs = 0;
unsigned long lastPublishMs = 0;
unsigned long lastMqttRetryMs = 0;
bool oledOk = false;

bool buzzerActive = false;
unsigned long buzzerEndMs = 0;

int btnLastRaw[4]              = {HIGH, HIGH, HIGH, HIGH};
int btnStable[4]               = {HIGH, HIGH, HIGH, HIGH};
unsigned long btnLastChange[4] = {0, 0, 0, 0};
unsigned long btnPressStart[4] = {0, 0, 0, 0};
bool btnLongFired[4]           = {false, false, false, false};

// ============================================================================
// 4. BUZZER, CAPTEUR & AFFICHAGE OLED
// ============================================================================
void triggerBuzzer(unsigned long durationMs, unsigned long now) {
  digitalWrite(PIN_BUZZER, HIGH);
  buzzerActive = true;
  buzzerEndMs = now + durationMs;
}

void updateBuzzer(unsigned long now) {
  if (buzzerActive && now >= buzzerEndMs) {
    digitalWrite(PIN_BUZZER, LOW);
    buzzerActive = false;
  }
}

void readSensorDht(unsigned long now) {
  if (now - lastDhtMs < DHT_INTERVAL_MS) return;
  lastDhtMs = now;

  float h = dht.readHumidity();
  float t = dht.readTemperature();

  if (!isnan(h) && !isnan(t)) {
    humidityPct = h;
    temperatureC = t;
  }
}

void drawScreen() {
  if (!oledOk) return;

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print(isRunning ? "RUN  " : "PAU  ");

  if (!isnan(temperatureC) && !isnan(humidityPct)) {
    display.print(temperatureC, 1);
    display.print("C ");
    display.print(humidityPct, 0);
    display.print("%");
  } else {
    display.print("DHT:--");
  }

  unsigned int mins = remainingSeconds / 60;
  unsigned int secs = remainingSeconds % 60;

  display.setTextSize(2);
  display.setCursor(0, 14);
  if (mins < 10) display.print("0");
  display.print(mins);
  display.print(":");
  if (secs < 10) display.print("0");
  display.print(secs);

  display.setTextSize(1);
  display.setCursor(0, 40);
  display.print("TEAM A");
  display.setCursor(80, 40);
  display.print("TEAM B");

  display.setTextSize(2);
  display.setCursor(10, 50);
  display.print(scoreA);
  display.setCursor(90, 50);
  display.print(scoreB);

  display.display();
}

// ============================================================================
// 5. MQTT TEMPS RÉEL
// ============================================================================
void publishState(unsigned long now) {
  if (!mqttClient.connected()) return;

  StaticJsonDocument<256> doc;
  doc["running"]       = isRunning;
  doc["remaining_sec"] = remainingSeconds;
  doc["score_a"]       = scoreA;
  doc["score_b"]       = scoreB;
  doc["ts_ms"]         = now;

  if (isnan(temperatureC)) doc["temperature_c"] = nullptr;
  else doc["temperature_c"] = round(temperatureC * 10.0) / 10.0;

  if (isnan(humidityPct)) doc["humidity_pct"] = nullptr;
  else doc["humidity_pct"] = round(humidityPct * 10.0) / 10.0;

  char out[256];
  size_t len = serializeJson(doc, out);
  mqttClient.publish(TOPIC_STATE, out, len);
  lastPublishMs = now;
  mqttClient.loop();
}

void handleRemoteCommand(const String& rawCmd, unsigned long now) {
  String cmd = rawCmd;
  cmd.trim();

  if (cmd.startsWith("{")) {
    StaticJsonDocument<128> doc;
    DeserializationError err = deserializeJson(doc, cmd);
    if (!err && doc.containsKey("cmd")) {
      cmd = String((const char*)doc["cmd"]);
    }
  }

  bool changed = true;

  if (cmd == "start") {
    isRunning = true;
    lastTickMs = now;
    triggerBuzzer(120, now);
  } else if (cmd == "pause") {
    isRunning = false;
    triggerBuzzer(100, now);
  } else if (cmd == "reset") {
    isRunning = false;
    remainingSeconds = MATCH_DURATION_SEC;
    scoreA = 0;
    scoreB = 0;
    triggerBuzzer(120, now);
  } else if (cmd == "goal_a_inc") {
    scoreA++;
    triggerBuzzer(200, now);
  } else if (cmd == "goal_a_dec") {
    if (scoreA > 0) scoreA--;
    triggerBuzzer(80, now);
  } else if (cmd == "goal_b_inc") {
    scoreB++;
    triggerBuzzer(200, now);
  } else if (cmd == "goal_b_dec") {
    if (scoreB > 0) scoreB--;
    triggerBuzzer(80, now);
  } else {
    changed = false;
  }

  if (changed) {
    drawScreen();
    publishState(now);
  }
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  (void)topic;
  String msg;
  msg.reserve(length);
  for (unsigned int i = 0; i < length; i++) {
    msg += (char)payload[i];
  }
  handleRemoteCommand(msg, millis());
}

void connectWiFiNonBlocking() {
  if (WiFi.status() == WL_CONNECTED) return;

  static unsigned long lastWifiTryMs = 0;
  unsigned long now = millis();
  if (lastWifiTryMs == 0 || (now - lastWifiTryMs >= 2000)) {
    lastWifiTryMs = now;
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
}

void serviceMqtt(unsigned long now) {
  if (WiFi.status() != WL_CONNECTED) return;

  if (!mqttClient.connected()) {
    if (now - lastMqttRetryMs >= 1000) {
      lastMqttRetryMs = now;
      String clientId = "Terrain6-ESP32-" + String(random(0xffff), HEX);
      if (mqttClient.connect(clientId.c_str())) {
        mqttClient.subscribe(TOPIC_CMD, 1);
        publishState(now);
      }
    }
    return;
  }

  mqttClient.loop();
}

// ============================================================================
// 6. BOUTONS PHYSIQUES
// ============================================================================
int checkButton(int idx, unsigned long now) {
  int raw = digitalRead(BTN_PINS[idx]);

  if (raw != btnLastRaw[idx]) {
    btnLastChange[idx] = now;
    btnLastRaw[idx] = raw;
  }

  if ((now - btnLastChange[idx]) >= DEBOUNCE_MS) {
    if (raw != btnStable[idx]) {
      btnStable[idx] = raw;

      if (btnStable[idx] == LOW) {
        btnPressStart[idx] = now;
        btnLongFired[idx] = false;
      } else {
        if (!btnLongFired[idx]) {
          return 1;
        }
      }
    }

    if (btnStable[idx] == LOW && !btnLongFired[idx] && (now - btnPressStart[idx] >= LONG_PRESS_MS)) {
      btnLongFired[idx] = true;
      return 2;
    }
  }

  return 0;
}

// ============================================================================
// 7. SETUP & LOOP
// ============================================================================
void setup() {
  Serial.begin(115200);
  delay(150);

  for (int i = 0; i < 4; i++) {
    pinMode(BTN_PINS[i], INPUT_PULLUP);
  }

  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);

  dht.begin();

  Wire.begin(21, 22);
  Wire.setClock(400000);
  if (display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    oledOk = true;
  } else if (display.begin(SSD1306_SWITCHCAPVCC, 0x3D)) {
    oledOk = true;
  } else {
    oledOk = false;
  }

  unsigned long now = millis();
  lastTickMs = now;
  lastDhtMs = now - DHT_INTERVAL_MS;
  readSensorDht(now);
  drawScreen();

  connectWiFiNonBlocking();
  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
  mqttClient.setKeepAlive(10);
  mqttClient.setSocketTimeout(2);
  mqttClient.setCallback(mqttCallback);
}

void loop() {
  unsigned long now = millis();
  connectWiFiNonBlocking();
  serviceMqtt(now);

  bool needRedraw = false;
  bool forcePublish = false;

  updateBuzzer(now);

  float prevT = temperatureC;
  float prevH = humidityPct;
  readSensorDht(now);
  if ((isnan(prevT) != isnan(temperatureC)) ||
      (!isnan(temperatureC) && (temperatureC != prevT || humidityPct != prevH))) {
    needRedraw = true;
    forcePublish = true;
  }

  // 0 : Start / Pause
  int evStart = checkButton(0, now);
  if (evStart == 1) {
    isRunning = !isRunning;
    lastTickMs = now;
    triggerBuzzer(120, now);
    needRedraw = true;
    forcePublish = true;
  }

  // 1 : Team A (court = +1, long = -1)
  int evA = checkButton(1, now);
  if (evA == 1) {
    scoreA++;
    triggerBuzzer(200, now);
    needRedraw = true;
    forcePublish = true;
  } else if (evA == 2) {
    if (scoreA > 0) scoreA--;
    triggerBuzzer(80, now);
    needRedraw = true;
    forcePublish = true;
  }

  // 2 : Team B (court = +1, long = -1)
  int evB = checkButton(2, now);
  if (evB == 1) {
    scoreB++;
    triggerBuzzer(200, now);
    needRedraw = true;
    forcePublish = true;
  } else if (evB == 2) {
    if (scoreB > 0) scoreB--;
    triggerBuzzer(80, now);
    needRedraw = true;
    forcePublish = true;
  }

  // 3 : Reset (90:00)
  int evReset = checkButton(3, now);
  if (evReset == 1) {
    isRunning = false;
    remainingSeconds = MATCH_DURATION_SEC;
    scoreA = 0;
    scoreB = 0;
    triggerBuzzer(120, now);
    needRedraw = true;
    forcePublish = true;
  }

  // Décompte chrono chaque seconde
  if (isRunning && (now - lastTickMs >= 1000)) {
    lastTickMs += 1000;
    if (remainingSeconds > 0) {
      remainingSeconds--;
      needRedraw = true;
      forcePublish = true;
    } else {
      isRunning = false;
      triggerBuzzer(600, now);
      needRedraw = true;
      forcePublish = true;
    }
  }

  if (needRedraw) {
    drawScreen();
  }

  if (forcePublish || (now - lastPublishMs >= PUBLISH_INTERVAL_MS)) {
    publishState(now);
  }
}