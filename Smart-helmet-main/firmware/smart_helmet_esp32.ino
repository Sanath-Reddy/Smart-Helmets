/*
  Smart Helmet – ESP32 (WiFi + GPS + MPU6050)
  Features:
  - WebSocket real-time telemetry to dashboard
  - MPU6050 accident detection with hysteresis
  - GPS tracking with fix validation
  - Offline circular buffer with retry
  - Non-blocking millis() timing
  - WiFi reconnect with exponential backoff
  - SMS alerts via Twilio (server-side)
*/

#include <WiFi.h>
#include <ArduinoWebsockets.h>
#include <TinyGPSPlus.h>
#include <Wire.h>
#include <MPU6050.h>

using namespace websockets;

// ========== CONFIG ==========
const char* SSID = "YOUR_WIFI";
const char* PASSWORD = "YOUR_PASSWORD";
const char* WS_SERVER = "ws://192.168.1.5:3000";

// ========== PINS ==========
#define GPS_RX 16
#define GPS_TX 17

// ========== THRESHOLDS ==========
const int16_t ACCEL_THRESHOLD = 19000;      // ~2.3g (raw MPU6050)
const int16_t GYRO_THRESHOLD = 14000;       // deg/s
const unsigned long ACCIDENT_LATCH_MS = 8000;

// ========== TIMING ==========
const unsigned long TELEMETRY_INTERVAL_MS = 5000;
const unsigned long WIFI_RECONNECT_INTERVAL_MS = 10000;
const unsigned long GPS_TIMEOUT_MS = 30000;

// ========== GLOBALS ==========
HardwareSerial gpsSerial(1);
TinyGPSPlus gps;
MPU6050 mpu;
WebsocketsClient ws;

bool wifiConnected = false;
bool wsConnected = false;
bool sosActive = false;
bool accidentDetected = false;
unsigned long accidentLatchedAt = 0;
unsigned long lastSendMs = 0;
unsigned long lastWifiRetryMs = 0;
unsigned long wifiReconnectBackoff = 1000;

// ========== FORWARD DECLARATIONS ==========
// Arduino IDE sometimes fails to auto-generate prototypes in larger sketches.
// These forward declarations prevent "not declared in this scope" errors.
void connectWebSocket();

struct Telemetry {
  double lat;
  double lon;
  float speed;
  int16_t ax, ay, az;
  int16_t gx, gy, gz;
  bool sos;
  bool accident;
  unsigned long ms;
};

// ========== CIRCULAR BUFFER ==========
const uint8_t BUF_SIZE = 12;
Telemetry telBuf[BUF_SIZE];
uint8_t bufHead = 0, bufCount = 0;

void bufPush(const Telemetry& t) {
  telBuf[(bufHead + bufCount) % BUF_SIZE] = t;
  if (bufCount < BUF_SIZE) bufCount++;
  else bufHead = (bufHead + 1) % BUF_SIZE;
}

bool bufPop(Telemetry& t) {
  if (bufCount == 0) return false;
  t = telBuf[bufHead];
  bufHead = (bufHead + 1) % BUF_SIZE;
  bufCount--;
  return true;
}

// ========== TIMING HELPERS ==========
bool elapsed(unsigned long since, unsigned long dur) {
  return (long)(millis() - since) >= (long)dur;
}

// ========== WIFI & WEBSOCKET ==========
void onWSMessage(WebsocketsMessage msg) {
  Serial.println("WS RX: " + msg.data());
  
  String data = msg.data();
  
  // Handle SOS command from web dashboard
  if (data.indexOf("\"type\":\"sosTrigger\"") >= 0) {
    if (data.indexOf("\"active\":true") >= 0) {
      sosActive = true;
      Serial.println("SOS activated from web dashboard!");
    } else if (data.indexOf("\"active\":false") >= 0) {
      sosActive = false;
      Serial.println("SOS deactivated from web dashboard");
    }
  }
}

void setupWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.println("Connecting WiFi...");
  WiFi.begin(SSID, PASSWORD);
}

void pollWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!wifiConnected) {
      Serial.println("WiFi connected");
      wifiConnected = true;
      wifiReconnectBackoff = 1000;
      connectWebSocket();
    }
  } else {
    if (wifiConnected) {
      Serial.println("WiFi lost");
      wifiConnected = false;
      wsConnected = false;
    }
    if (elapsed(lastWifiRetryMs, wifiReconnectBackoff)) {
      setupWiFi();
      lastWifiRetryMs = millis();
      wifiReconnectBackoff = min(120000UL, wifiReconnectBackoff * 2);
    }
  }
}

void connectWebSocket() {
  if (wsConnected) return;
  Serial.print("Connecting WebSocket to: ");
  Serial.println(WS_SERVER);
  
  ws.onMessage(onWSMessage);
  ws.onEvent([](WebsocketsEvent event, String data) {
    if (event == WebsocketsEvent::ConnectionClosed) {
      Serial.println("WS Disconnected");
      wsConnected = false;
    }
  });
  
  if (ws.connect(WS_SERVER)) {
    Serial.println("✓ WebSocket connected");
    wsConnected = true;
  } else {
    Serial.println("✗ WebSocket connection failed");
  }
}

void pollWebSocket() {
  if (wsConnected) {
    ws.poll();
  }
}

// ========== GPS ==========
void pollGPS() {
  while (gpsSerial.available()) {
    gps.encode(gpsSerial.read());
  }
}

bool hasGPSFix() {
  return gps.location.isValid() && gps.location.age() < GPS_TIMEOUT_MS;
}

// ========== IMU ==========
bool imuInit() {
  Wire.begin();
  mpu.initialize();
  return mpu.testConnection();
}

void readIMU(int16_t& ax, int16_t& ay, int16_t& az, int16_t& gx, int16_t& gy, int16_t& gz) {
  mpu.getMotion6(&ax, &ay, &az, &gx, &gy, &gz);
}

// ========== ACCIDENT DETECTION ==========
void checkAccident(int16_t ax, int16_t ay, int16_t az, int16_t gx, int16_t gy, int16_t gz) {
  if (!accidentDetected && 
      (abs(ax) > ACCEL_THRESHOLD || abs(ay) > ACCEL_THRESHOLD || abs(az) > ACCEL_THRESHOLD ||
       abs(gx) > GYRO_THRESHOLD || abs(gy) > GYRO_THRESHOLD || abs(gz) > GYRO_THRESHOLD)) {
    accidentDetected = true;
    accidentLatchedAt = millis();
    sosActive = true;
    Serial.println("ACCIDENT DETECTED!");
  }
  if (accidentDetected && elapsed(accidentLatchedAt, ACCIDENT_LATCH_MS)) {
    accidentDetected = false;
    sosActive = false;  // Reset SOS when accident latch ends
  }
}

// ========== TELEMETRY ==========
String makeJSON(const Telemetry& t) {
  String j = "{";
  j += "\"lat\":" + String(t.lat, 6) + ",";
  j += "\"lon\":" + String(t.lon, 6) + ",";
  j += "\"spd\":" + String(t.speed, 1) + ",";
  j += "\"ax\":" + String(t.ax) + ",";
  j += "\"ay\":" + String(t.ay) + ",";
  j += "\"az\":" + String(t.az) + ",";
  j += "\"gx\":" + String(t.gx) + ",";
  j += "\"gy\":" + String(t.gy) + ",";
  j += "\"gz\":" + String(t.gz) + ",";
  j += "\"sos\":" + String(sosActive ? "true" : "false") + ",";
  j += "\"accident\":" + String(accidentDetected ? "true" : "false");
  j += "}";
  return j;
}

Telemetry readTelemetry() {
  int16_t ax, ay, az, gx, gy, gz;
  readIMU(ax, ay, az, gx, gy, gz);
  Telemetry t{};
  t.lat = hasGPSFix() ? gps.location.lat() : 0.0;
  t.lon = hasGPSFix() ? gps.location.lng() : 0.0;
  t.speed = gps.speed.isValid() ? gps.speed.kmph() : 0.0;
  t.ax = ax; t.ay = ay; t.az = az;
  t.gx = gx; t.gy = gy; t.gz = gz;
  t.sos = sosActive;
  t.accident = accidentDetected;
  t.ms = millis();
  return t;
}

bool sendViaWebSocket(const Telemetry& t) {
  if (!wsConnected) return false;
  String json = makeJSON(t);
  if (!ws.send(json)) {
    Serial.println("✗ WS send failed");
    return false;
  }
  return true;
}

void flushBuffer() {
  Telemetry t;
  while (bufPop(t)) {
    if (!sendViaWebSocket(t)) {
      bufPush(t);
      break;
    }
  }
}

// ========== SETUP ==========
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n\nSmart Helmet ESP32 Booting...");
  
  // Config check
  Serial.println("=== CONFIG ===");
  Serial.print("SSID: ");
  Serial.println(SSID);
  Serial.print("WS_SERVER: ");
  Serial.println(WS_SERVER);

  Serial.println("Initializing GPS serial...");
  gpsSerial.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);
  Serial.println("GPS serial initialized");

  Serial.println("Initializing IMU...");
  if (!imuInit()) {
    Serial.println("✗ IMU init failed!");
  } else {
    Serial.println("IMU initialized");
  }

  Serial.println("Setting up WiFi...");
  setupWiFi();
  Serial.println("Setup complete");
}

// ========== LOOP ==========
void loop() {
  pollGPS();
  // pollSOSButton() - Not used, SOS handled via web interface
  pollWiFi();
  pollWebSocket();

  // Read IMU once and use for both accident check and telemetry
  int16_t ax, ay, az, gx, gy, gz;
  readIMU(ax, ay, az, gx, gy, gz);
  checkAccident(ax, ay, az, gx, gy, gz);
  
  // Build telemetry with current IMU values
  Telemetry t = readTelemetry();

  bool due = elapsed(lastSendMs, TELEMETRY_INTERVAL_MS);
  bool urgent = sosActive || accidentDetected;

  if (due || urgent) {
    lastSendMs = millis();
    if (sendViaWebSocket(t)) {
      flushBuffer();
    } else {
      bufPush(t);
    }
  }

  delay(10);
}