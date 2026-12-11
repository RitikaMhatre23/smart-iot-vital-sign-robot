/*
 * Smart IoT Vital Sign Monitoring Robot - ESP32 firmware
 *
 *  - MAX30102 (I2C)  : PPG -> heart rate  HR = 60 / mean(dT_peak)
 *                      SpO2 via ratio of ratios  R = (AC_red/DC_red)/(AC_ir/DC_ir)
 *                      SpO2 ~= 110 - 25 R  (calibrate against a fingertip oximeter)
 *  - MLX90614 (I2C)  : contactless IR body temperature
 *  - DHT22           : room temperature + humidity
 *  - Wi-Fi + MQTT    : publishes JSON to  <base>/vitals  and  <base>/alert
 *  - UART2 <- Pi 4   : drive commands "M,<left>,<right>" (-255..255) -> L298N
 *
 * Libraries: SparkFun MAX3010x, Adafruit MLX90614, DHT sensor library,
 *            PubSubClient, ArduinoJson
 */
#include <WiFi.h>
#include <Wire.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <MAX30105.h>
#include <Adafruit_MLX90614.h>
#include <DHT.h>

// ---------------- Network ----------------
const char *WIFI_SSID   = "YOUR_WIFI";
const char *WIFI_PASS   = "YOUR_PASSWORD";
const char *MQTT_HOST   = "broker.hivemq.com";   // or ThingsBoard / local Mosquitto
const int   MQTT_PORT   = 1883;
const char *TOPIC_BASE  = "hospital/robot1";

// ---------------- Pins ----------------
const int DHT_PIN = 4;
const int ENA = 25, IN1 = 26, IN2 = 27;          // left motor (L298N)
const int ENB = 14, IN3 = 12, IN4 = 13;          // right motor
const int PI_RX = 16, PI_TX = 17;                // UART2 to Raspberry Pi

// ---------------- Alert thresholds (configurable) ----------------
const float HR_LOW = 50, HR_HIGH = 120;          // bpm
const float SPO2_LOW = 92;                       // %
const float TEMP_HIGH = 38.0;                    // degC

// ---------------- PPG sampling ----------------
const int FS = 100;                              // samples per second
const int N  = 400;                              // 4 s window
uint32_t irBuf[N], redBuf[N];
const uint32_t FINGER_THRESHOLD = 50000;         // IR DC level when a finger is present

MAX30105 ppg;
Adafruit_MLX90614 mlx;
DHT dht(DHT_PIN, DHT22);
WiFiClient net;
PubSubClient mqtt(net);
String piLine;

// ---------------- Motors ----------------
void setMotor(int en, int a, int b, int pwm) {
  digitalWrite(a, pwm >= 0);
  digitalWrite(b, pwm < 0);
  analogWrite(en, constrain(abs(pwm), 0, 255));
}
void drive(int left, int right) {
  setMotor(ENA, IN1, IN2, left);
  setMotor(ENB, IN3, IN4, right);
}

void handlePi() {                                // "M,<left>,<right>" from Raspberry Pi
  while (Serial2.available()) {
    char c = Serial2.read();
    if (c != '\n') { if (piLine.length() < 32) piLine += c; continue; }
    if (piLine.startsWith("M,")) {
      int comma = piLine.indexOf(',', 2);
      drive(piLine.substring(2, comma).toInt(), piLine.substring(comma + 1).toInt());
    }
    piLine = "";
  }
}

// ---------------- Signal processing ----------------
struct Vitals { float hr; float spo2; bool valid; };

Vitals computeVitals() {
  Vitals v = {0, 0, false};

  // DC components
  double irDC = 0, redDC = 0;
  for (int i = 0; i < N; i++) { irDC += irBuf[i]; redDC += redBuf[i]; }
  irDC /= N; redDC /= N;
  if (irDC < FINGER_THRESHOLD) return v;         // no finger on the sensor

  // AC components (RMS around the mean)
  double irAC = 0, redAC = 0;
  for (int i = 0; i < N; i++) {
    irAC  += sq(irBuf[i]  - irDC);
    redAC += sq(redBuf[i] - redDC);
  }
  irAC = sqrt(irAC / N); redAC = sqrt(redAC / N);

  // SpO2 - ratio of ratios
  double R = (redAC / redDC) / (irAC / irDC);
  v.spo2 = constrain(110.0 - 25.0 * R, 70.0, 100.0);

  // Heart rate - peaks of the smoothed, mean-removed IR signal
  static float s[N];
  for (int i = 0; i < N; i++) {
    int a = max(0, i - 2), b = min(N - 1, i + 2);
    double sum = 0;
    for (int k = a; k <= b; k++) sum += irBuf[k];
    s[i] = sum / (b - a + 1) - irDC;
  }
  const int MIN_GAP = FS * 60 / 200;             // ignore peaks faster than 200 bpm
  int last = -MIN_GAP, peaks = 0; long gapSum = 0;
  for (int i = 1; i < N - 1; i++) {
    if (s[i] > 0 && s[i] > s[i - 1] && s[i] >= s[i + 1] && i - last >= MIN_GAP) {
      if (peaks > 0) gapSum += i - last;
      last = i; peaks++;
    }
  }
  if (peaks < 3) return v;
  float meanGapSec = (float)gapSum / (peaks - 1) / FS;
  v.hr = 60.0 / meanGapSec;                      // HR = 60 / dT_peak
  v.valid = v.hr > 30 && v.hr < 220;
  return v;
}

bool samplePPG() {
  for (int i = 0; i < N; i++) {
    while (!ppg.available()) { ppg.check(); handlePi(); }
    redBuf[i] = ppg.getRed();
    irBuf[i]  = ppg.getIR();
    ppg.nextSample();
  }
  return true;
}

// ---------------- Networking ----------------
void ensureConnections() {
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) delay(250);
  }
  if (WiFi.status() == WL_CONNECTED && !mqtt.connected()) {
    String id = "vital-robot-" + String((uint32_t)ESP.getEfuseMac(), HEX);
    mqtt.connect(id.c_str());
  }
}

void publish(const char *sub, JsonDocument &doc) {
  char buf[256];
  serializeJson(doc, buf);
  String topic = String(TOPIC_BASE) + "/" + sub;
  if (mqtt.connected()) mqtt.publish(topic.c_str(), buf);
  Serial.println(buf);                           // also to USB / Pi for the touchscreen UI
  Serial2.println(buf);
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(115200, SERIAL_8N1, PI_RX, PI_TX);
  int outs[] = {ENA, IN1, IN2, ENB, IN3, IN4};
  for (int p : outs) pinMode(p, OUTPUT);
  drive(0, 0);

  Wire.begin();
  if (!ppg.begin(Wire, I2C_SPEED_FAST)) Serial.println("MAX30102 not found");
  // ledBrightness, sampleAverage, ledMode(2 = red+IR), sampleRate, pulseWidth, adcRange
  ppg.setup(0x1F, 4, 2, 400, 411, 4096);         // 400 Hz / 4 averaging = 100 Hz
  if (!mlx.begin()) Serial.println("MLX90614 not found");
  dht.begin();

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  ensureConnections();
  Serial.println("Vital sign robot ready");
}

void loop() {
  handlePi();
  ensureConnections();
  mqtt.loop();

  samplePPG();                                   // 4 s window
  Vitals v = computeVitals();
  float bodyT = mlx.readObjectTempC();
  float roomT = dht.readTemperature();
  float rh    = dht.readHumidity();

  JsonDocument doc;
  doc["finger"] = v.valid;
  if (v.valid) { doc["hr"] = round(v.hr); doc["spo2"] = round(v.spo2); }
  doc["body_temp"] = round(bodyT * 10) / 10.0;
  if (!isnan(roomT)) doc["room_temp"] = round(roomT * 10) / 10.0;
  if (!isnan(rh))    doc["humidity"]  = round(rh);
  doc["uptime_s"] = millis() / 1000;
  publish("vitals", doc);

  // Out-of-range check -> alert topic for staff
  String reason = "";
  if (v.valid && (v.hr < HR_LOW || v.hr > HR_HIGH)) reason += "heart_rate ";
  if (v.valid && v.spo2 < SPO2_LOW)                 reason += "spo2 ";
  if (bodyT >= TEMP_HIGH)                           reason += "body_temp ";
  if (reason.length()) {
    JsonDocument alert;
    alert["alert"] = reason;
    alert["hr"] = v.valid ? round(v.hr) : 0;
    alert["spo2"] = v.valid ? round(v.spo2) : 0;
    alert["body_temp"] = bodyT;
    publish("alert", alert);
  }
}
